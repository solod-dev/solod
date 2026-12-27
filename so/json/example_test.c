#include "so/bytes/bytes.h"
#include "so/json/json.h"
#include "so/strings/strings.h"
#include "so/testing/testing.h"

typedef struct {
    so_string currency;
    int64_t amount;
} money;

static void money_encode(const money* m, json_encoder* enc) {
    json_encoder_begin_object(enc);
    json_encoder_cstr(enc, "currency");
    json_encoder_str(enc, m->currency);
    json_encoder_cstr(enc, "amount");
    json_encoder_int(enc, m->amount);
    json_encoder_end_object(enc);
}

static so_error* money_decode(money* m, mem_allocator* a, json_decoder* dec) {
    if (json_decoder_kind(dec) != json_kind_obj_beg) {
        json_decoder_skip(dec);
        return &json_err_kind;
    }
    while (json_decoder_next(dec) && json_decoder_kind(dec) == json_kind_string) {
        so_string key = json_decoder_str(dec);
        if (so_string_eq(key, so_str("currency"))) {
            json_decoder_next(dec);
            m->currency = strings_clone(a, json_decoder_str(dec));
        } else if (so_string_eq(key, so_str("amount"))) {
            json_decoder_next(dec);
            m->amount = json_decoder_int(dec);
        } else {
            json_decoder_next(dec);
            json_decoder_skip(dec);
        }
    }
    return json_decoder_err(dec);
}

static void money_free(money* m, mem_allocator* a) {
    mem_delete_string(a, m->currency);
    *m = (money){0};
}

typedef struct {
    so_string name;
    money balance;
} person;

static void person_encode(const person* p, json_encoder* enc) {
    json_encoder_begin_object(enc);
    json_encoder_cstr(enc, "name");
    json_encoder_str(enc, p->name);
    json_encoder_cstr(enc, "balance");
    money_encode(&p->balance, enc);
    json_encoder_end_object(enc);
}

static so_error* person_decode(person* p, mem_allocator* a, json_decoder* dec) {
    if (json_decoder_kind(dec) != json_kind_obj_beg) {
        json_decoder_skip(dec);
        return &json_err_kind;
    }
    while (json_decoder_next(dec) && json_decoder_kind(dec) == json_kind_string) {
        so_string key = json_decoder_str(dec);
        if (so_string_eq(key, so_str("name"))) {
            json_decoder_next(dec);
            p->name = strings_clone(a, json_decoder_str(dec));
        } else if (so_string_eq(key, so_str("balance"))) {
            json_decoder_next(dec);
            money_decode(&p->balance, a, dec);
        } else {
            json_decoder_next(dec);
            json_decoder_skip(dec);
        }
    }
    return json_decoder_err(dec);
}

static void person_free(person* p, mem_allocator* a) {
    mem_delete_string(a, p->name);
    money_free(&p->balance, a);
    *p = (person){0};
}

static void example_encoder(testing_t* t) {
    so_byte buf[256];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, sizeof(buf)});
    json_encoder enc = json_new_encoder(bytes_buffer_as_writer(&out));

    person p = {
        .name = so_str("Alice"),
        .balance = {.currency = so_str("USD"), .amount = 100},
    };
    person_encode(&p, &enc);
    json_encoder_flush(&enc);

    testing_want_equal(t, json_encoder_err(&enc), NULL);
    testing_want_equal(t, bytes_buffer_string(&out),
                       so_str("{\"name\":\"Alice\",\"balance\":{\"currency\":\"USD\",\"amount\":100}}"));
}

static void example_encoder_indent(testing_t* t) {
    so_byte buf[256];
    bytes_buffer out = bytes_fixed_buffer((so_bytes){buf, 0, sizeof(buf)});
    json_encoder enc = json_new_encoder_indent(bytes_buffer_as_writer(&out), so_str("  "));

    person p = {
        .name = so_str("Alice"),
        .balance = {.currency = so_str("USD"), .amount = 100},
    };
    person_encode(&p, &enc);
    json_encoder_flush(&enc);

    testing_want_equal(t, json_encoder_err(&enc), NULL);
    testing_want_equal(t, bytes_buffer_string(&out),
                       so_str("{\n"
                              "  \"name\": \"Alice\",\n"
                              "  \"balance\": {\n"
                              "    \"currency\": \"USD\",\n"
                              "    \"amount\": 100\n"
                              "  }\n"
                              "}"));
}

static void example_bytes_decoder(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string src = so_str("{\"name\":\"Alice\",\"balance\":{\"currency\":\"USD\",\"amount\":100}}");

    json_decoder dec = json_bytes_decoder(a, so_string_bytes(src));
    person p = {0};

    json_decoder_next(&dec);
    so_error* err = person_decode(&p, a, &dec);

    testing_want_equal(t, err, NULL);
    testing_want_equal(t, p.name, so_str("Alice"));
    testing_want_equal(t, p.balance.currency, so_str("USD"));
    testing_want_equal(t, p.balance.amount, (int64_t)100);

    person_free(&p, a);
    json_decoder_free(&dec);
}

static void example_stream_decoder(testing_t* t) {
    mem_allocator* a = testing_allocator(t);
    so_string src = so_str("{\"name\":\"Bob\",\"extra\":[1,2],\"balance\":{\"currency\":\"EUR\",\"amount\":50}}");
    strings_reader sr = strings_new_reader(src);

    json_decoder dec = json_new_decoder(a, strings_reader_as_reader(&sr));
    person p = {0};

    json_decoder_next(&dec);
    so_error* err = person_decode(&p, a, &dec);

    testing_want_equal(t, err, NULL);
    testing_want_equal(t, p.name, so_str("Bob"));
    testing_want_equal(t, p.balance.currency, so_str("EUR"));
    testing_want_equal(t, p.balance.amount, (int64_t)50);

    person_free(&p, a);
    json_decoder_free(&dec);
}

static const testing_test examples[] = {
    {"encoder", example_encoder},
    {"encoder_indent", example_encoder_indent},
    {"bytes_decoder", example_bytes_decoder},
    {"stream_decoder", example_stream_decoder},
};

const testing_suite json_examples = {"json/example", examples, so_countof(examples)};
