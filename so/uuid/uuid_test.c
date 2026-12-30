#include "so/testing/testing.h"
#include "so/uuid/uuid.h"

static void test_nil_and_max(testing_t* t) {
    uuid_uuid zero = {0};
    uuid_uuid nil = uuid_nil();
    uuid_uuid max = uuid_max();

    testing_want_true(t, uuid_equal(zero, nil));
    testing_want_true(t, !uuid_equal(nil, max));
    testing_want_equal(t, uuid_version(nil), 0);
    testing_want_equal(t, uuid_version(max), 15);

    so_byte buf[uuid_len];
    so_bytes dst = so_make_slice(so_bytes, buf);
    testing_want_equal(t, uuid_string(nil, dst), so_str("00000000-0000-0000-0000-000000000000"));
    testing_want_equal(t, uuid_string(max, dst), so_str("ffffffff-ffff-ffff-ffff-ffffffffffff"));
}

static void test_parse_valid(testing_t* t) {
    const so_string canonical = so_str("f81d4fae-7dec-11d0-a765-00a0c91e6bf6");
    const so_string inputs[] = {
        so_str("f81d4fae-7dec-11d0-a765-00a0c91e6bf6"),
        so_str("F81D4FAE-7DEC-11D0-A765-00A0C91E6BF6"),
        so_str("f81d4FAE-7dec-11D0-a765-00a0C91e6bf6"),
        so_str("{f81d4fae-7dec-11d0-a765-00a0c91e6bf6}"),
        so_str("{F81D4FAE-7DEC-11D0-A765-00A0C91E6BF6}"),
        so_str("urn:uuid:f81d4fae-7dec-11d0-a765-00a0c91e6bf6"),
        so_str("urn:uuid:F81D4FAE-7DEC-11D0-A765-00A0C91E6BF6"),
        so_str("f81d4fae7dec11d0a76500a0c91e6bf6"),
        so_str("F81D4FAE7DEC11D0A76500A0C91E6BF6"),
    };

    const so_byte want_bytes[16] = {
        0xf8,
        0x1d,
        0x4f,
        0xae,
        0x7d,
        0xec,
        0x11,
        0xd0,
        0xa7,
        0x65,
        0x00,
        0xa0,
        0xc9,
        0x1e,
        0x6b,
        0xf6,
    };
    uuid_uuid want;
    memcpy(want.bytes, want_bytes, sizeof(want_bytes));

    so_byte buf[uuid_len];
    for (so_int i = 0; i < so_countof(inputs); i++) {
        uuid_uuid got;
        so_error* err = uuid_parse(inputs[i], &got);
        testing_want_equal(t, err, NULL);
        testing_want_true(t, uuid_equal(got, want));
        testing_want_equal(t, uuid_version(got), 1);
        testing_want_equal(t, uuid_string(got, so_make_slice(so_bytes, buf)), canonical);
    }

    // Nil and Max parse cleanly.
    uuid_uuid u;
    testing_want_equal(t, uuid_parse(so_str("00000000-0000-0000-0000-000000000000"), &u), NULL);
    testing_want_true(t, uuid_equal(u, uuid_nil()));
    testing_want_equal(t, uuid_parse(so_str("ffffffff-ffff-ffff-ffff-ffffffffffff"), &u), NULL);
    testing_want_true(t, uuid_equal(u, uuid_max()));
}

static void test_parse_invalid(testing_t* t) {
    const so_string bad[] = {
        so_str(""),
        so_str("00000000-0000-0000-0000-00000000000"),
        so_str("00000000-0000-0000-0000-0000000000000"),
        so_str("0000-0000-0000-0000-0000-0000-0000-0000"),
        so_str("f81d4fae_7dec-11d0-a765-00a0c91e6bf6"),
        so_str("f81d4fae-7dec_11d0-a765-00a0c91e6bf6"),
        so_str("f81d4fae-7dec-11d0_a765-00a0c91e6bf6"),
        so_str("f81d4fae-7dec-11d0-a765_00a0c91e6bf6"),
        so_str("g81d4fae-7dec-11d0-a765-00a0c91e6bf6"),
        so_str("f81d4fae-7dec-11d0-a765-00a0c91e6bfz"),
        so_str("g81d4fae7dec11d0a76500a0c91e6bf6"),
        so_str("{f81d4fae-7dec-11d0-a765-00a0c91e6bf6]"),
        so_str("[f81d4fae-7dec-11d0-a765-00a0c91e6bf6}"),
        so_str("URN:UUID:f81d4fae-7dec-11d0-a765-00a0c91e6bf6"),
        so_str("urn:xxxx:f81d4fae-7dec-11d0-a765-00a0c91e6bf6"),
        so_str("urn:uuid:f81d4fae7dec11d0a76500a0c91e6bf6"),
        so_str("f81d4fae7dec11d0a76500a0c91e6bf"),
        so_str("f81d4fae7dec11d0a76500a0c91e6bf60"),
    };

    for (so_int i = 0; i < so_countof(bad); i++) {
        uuid_uuid got = uuid_max();
        so_error* err = uuid_parse(bad[i], &got);
        testing_want_equal(t, err, &uuid_err_invalid);
        testing_want_true(t, uuid_equal(got, uuid_nil()));
    }
}

static void test_must_parse(testing_t* t) {
    uuid_uuid u = uuid_must_parse(so_str("919108f7-52d1-4320-9bac-f847db4148a8"));
    testing_want_equal(t, uuid_version(u), 4);
    testing_want_equal(t, (so_int)(u.bytes[8] >> 6), 2);
}

static void test_new_v4(testing_t* t) {
    uuid_uuid prev = uuid_nil();
    so_byte buf[uuid_len];
    for (so_int i = 0; i < 32; i++) {
        uuid_uuid u = uuid_new_v4();
        testing_want_equal(t, uuid_version(u), 4);
        testing_want_equal(t, (so_int)(u.bytes[8] >> 6), 2);
        testing_want_true(t, !uuid_equal(u, prev));
        testing_want_true(t, time_time_is_zero(uuid_time(u)));

        so_string s = uuid_string(u, so_make_slice(so_bytes, buf));
        uuid_uuid parsed;
        testing_want_equal(t, uuid_parse(s, &parsed), NULL);
        testing_want_true(t, uuid_equal(parsed, u));
        prev = u;
    }
}

static void test_new_v7(testing_t* t) {
    time_time before = time_time_truncate(time_now(), time_millisecond);
    uuid_uuid u1 = uuid_new_v7();
    time_sleep(2 * time_millisecond);
    uuid_uuid u2 = uuid_new_v7();
    time_time after = time_time_add(time_now(), time_millisecond);

    testing_want_equal(t, uuid_version(u1), 7);
    testing_want_equal(t, (so_int)(u1.bytes[8] >> 6), 2);
    testing_want_equal(t, uuid_version(u2), 7);
    testing_want_equal(t, (so_int)(u2.bytes[8] >> 6), 2);

    testing_want_true(t, uuid_compare(u1, u2) < 0);

    time_time t1 = uuid_time(u1);
    time_time t2 = uuid_time(u2);
    testing_want_true(t, !time_time_before(t1, before));
    testing_want_true(t, !time_time_after(t2, after));
    testing_want_true(t, time_time_before(t1, t2));
}

static void test_new_v7_at_and_time(testing_t* t) {
    // RFC 9562 Appendix A.6 test vector: 2022-02-22T19:22:22.000Z.
    uuid_uuid rfc = uuid_must_parse(so_str("017f22e2-79b0-7cc3-98c4-dc0c0c07398f"));
    testing_want_equal(t, uuid_version(rfc), 7);
    testing_want_true(t, time_time_equal(uuid_time(rfc), time_unix_milli(1645557742000LL)));

    // Exact millisecond timestamp round-trips.
    time_time ts = time_unix(1700000000, 456000000);
    uuid_uuid u = uuid_new_v7_at(ts);
    testing_want_equal(t, uuid_version(u), 7);
    testing_want_equal(t, (so_int)(u.bytes[8] >> 6), 2);
    testing_want_true(t, time_time_equal(uuid_time(u), ts));

    // Sub-millisecond fraction preserves ordering within the same millisecond.
    uuid_uuid a = uuid_new_v7_at(time_unix(1700000000, 100000));
    uuid_uuid b = uuid_new_v7_at(time_unix(1700000000, 500000));
    testing_want_true(t, uuid_compare(a, b) < 0);
    testing_want_true(t, time_time_equal(uuid_time(a), time_unix(1700000000, 0)));
    testing_want_true(t, time_time_equal(uuid_time(b), time_unix(1700000000, 0)));

    // Pre-epoch clamps to Unix epoch 0.
    uuid_uuid pre = uuid_new_v7_at(time_unix(-100, 0));
    testing_want_true(t, time_time_equal(uuid_time(pre), time_unix(0, 0)));

    // Beyond 48-bit ms range clamps to 0xffffffffffff ms.
    uuid_uuid far_future = uuid_new_v7_at(time_unix(300000000000LL, 0));
    testing_want_true(t, time_time_equal(uuid_time(far_future), time_unix_milli(0xffffffffffffLL)));

    // Non-v7 returns zero time.
    testing_want_true(t, time_time_is_zero(uuid_time(uuid_nil())));
    testing_want_true(t, time_time_is_zero(uuid_time(uuid_max())));
}

static void test_compare(testing_t* t) {
    uuid_uuid nil = uuid_nil();
    uuid_uuid max = uuid_max();
    uuid_uuid a = uuid_must_parse(so_str("00000000-0000-0000-0000-000000000001"));
    uuid_uuid b = uuid_must_parse(so_str("00000000-0000-0000-0000-000000000002"));
    uuid_uuid c = uuid_must_parse(so_str("80000000-0000-0000-0000-000000000000"));

    testing_want_equal(t, uuid_compare(nil, nil), 0);
    testing_want_equal(t, uuid_compare(nil, a), -1);
    testing_want_equal(t, uuid_compare(a, nil), 1);
    testing_want_equal(t, uuid_compare(a, b), -1);
    testing_want_equal(t, uuid_compare(b, a), 1);
    testing_want_equal(t, uuid_compare(b, c), -1);
    testing_want_equal(t, uuid_compare(c, max), -1);
    testing_want_equal(t, uuid_compare(max, c), 1);
}

static const testing_test tests[] = {
    {"nil_and_max", test_nil_and_max},
    {"parse_valid", test_parse_valid},
    {"parse_invalid", test_parse_invalid},
    {"must_parse", test_must_parse},
    {"new_v4", test_new_v4},
    {"new_v7", test_new_v7},
    {"new_v7_at_and_time", test_new_v7_at_and_time},
    {"compare", test_compare},
};

const testing_suite uuid_tests = {"uuid", tests, so_countof(tests)};
