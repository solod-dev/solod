// Package maps provides a typed, allocator-backed hash map.
//
// Declare a map type with maps_define:
//
//	maps_define(str_int_map, so_string, so_int);
//
// Create a map with maps_new (for built-in comparable key types) or
// maps_new_func (for custom key types such as structs). Built-in key types
// are bool, the standard integer types (char through unsigned long long, and
// typedefs such as so_int or uint64_t), float, double, so_string, void*, and
// const void*. For floating-point keys, -0.0 equals 0.0 and NaN is not equal
// to itself.
//
// The zero map is empty: reads, delete, clear, free, and iteration work on
// it, while maps_set panics. maps_new with cap 0 allocates lazily on the
// first maps_set; cap > 0 pre-allocates enough capacity for cap entries
// without resizing. Call maps_free when done.
//
// A map has a single owner and must not be copied while in use. Maps do not
// take ownership of string or pointer keys/values: callers manage their
// lifetimes.
#pragma once

#include "so/builtin/builtin.h"
#include "so/mem/mem.h"

// maps_hash_func hashes the key pointed to by key using seed.
typedef uint64_t (*maps_hash_func)(const void* key, uint64_t seed);

// maps_eq_func reports whether the keys pointed to by a and b are equal.
typedef bool (*maps_eq_func)(const void* a, const void* b);

// maps_hash computes a 64-bit hash of p with seed.
// Custom maps_hash_func implementations can use it to hash key bytes.
uint64_t maps_hash(so_bytes p, uint64_t seed);

// maps__raw holds the untyped table state embedded in every map type.
// All fields are private.
typedef struct maps__raw {
    mem_allocator* a;
    uint64_t* hdib;  // packed (hash48 << 16) | dib16; 0 means empty slot
    so_int len;
    so_int cap;
    so_int grow_at;
    uint64_t seed;
    maps_hash_func hash;
    maps_eq_func eq;
} maps__raw;

// maps_define declares a map type with the given name, key type, and value type.
// Its fields are private.
#define maps_define(Name, K, V) \
    typedef struct Name { \
        maps__raw raw; \
        K* keys; \
        V* vals; \
    } Name

// maps_new creates a map of type T using allocator a for a built-in key type.
// cap is a hint for the number of entries: 0 allocates lazily on the first
// maps_set; cap > 0 pre-allocates enough capacity for cap entries.
// Free the map with maps_free.
#define maps_new(T, a, cap) ({ \
    T maps_new__m = {0}; \
    maps__bufs maps_new__b = maps__init(&maps_new__m.raw, (a), (cap), maps__type_of(&maps_new__m), \
                                        maps__hash_func_for(__typeof__(*maps_new__m.keys)), \
                                        maps__eq_func_for(__typeof__(*maps_new__m.keys))); \
    maps_new__m.keys = maps_new__b.keys; \
    maps_new__m.vals = maps_new__b.vals; \
    maps_new__m; \
})

// maps_new_func creates a map of type T using custom hash and equality
// functions. Use this for struct keys, typed pointers, or custom equivalence
// (such as case-insensitive strings). Free the map with maps_free.
#define maps_new_func(T, a, cap, hash_fn, eq_fn) ({ \
    T maps_new__m = {0}; \
    maps__bufs maps_new__b = maps__init(&maps_new__m.raw, (a), (cap), maps__type_of(&maps_new__m), (hash_fn), (eq_fn)); \
    maps_new__m.keys = maps_new__b.keys; \
    maps_new__m.vals = maps_new__b.vals; \
    maps_new__m; \
})

// maps_len returns the number of entries in m.
#define maps_len(m) ((m)->raw.len)

// maps_has reports whether key is present in m.
#define maps_has(m, key) maps_lookup((m), (key), NULL)

// maps_lookup reports whether key is present in m. If out is not NULL, *out
// is set to the value for key, or the zero value if key is absent.
#define maps_lookup(m, key, out) ({ \
    __auto_type maps_lookup__m = (m); \
    __typeof__(*maps_lookup__m->keys) maps_lookup__k = (key); \
    __typeof__(*maps_lookup__m->vals)* maps_lookup__out = (out); \
    so_int maps_lookup__i = \
        maps__find(&maps_lookup__m->raw, maps_lookup__m->keys, (so_int)sizeof(*maps_lookup__m->keys), &maps_lookup__k); \
    if (maps_lookup__out != NULL) { \
        *maps_lookup__out = \
            maps_lookup__i >= 0 ? maps_lookup__m->vals[maps_lookup__i] : (__typeof__(*maps_lookup__m->vals)){0}; \
    } \
    (bool)(maps_lookup__i >= 0); \
})

// maps_get returns the value for key, or the zero value if key is absent.
#define maps_get(m, key) ({ \
    __auto_type maps_get__m = (m); \
    __typeof__(*maps_get__m->keys) maps_get__k = (key); \
    so_int maps_get__i = \
        maps__find(&maps_get__m->raw, maps_get__m->keys, (so_int)sizeof(*maps_get__m->keys), &maps_get__k); \
    maps_get__i >= 0 ? maps_get__m->vals[maps_get__i] : (__typeof__(*maps_get__m->vals)){0}; \
})

// maps_set sets key to val in m, overwriting any existing value.
// It panics if m is a zero map (not created with maps_new or maps_new_func).
#define maps_set(m, key, val) ({ \
    __auto_type maps_set__m = (m); \
    __typeof__(*maps_set__m->keys) maps_set__k = (key); \
    __typeof__(*maps_set__m->vals) maps_set__v = (val); \
    maps__bufs maps_set__b = {maps_set__m->keys, maps_set__m->vals}; \
    maps__set(&maps_set__m->raw, &maps_set__b, maps__type_of(maps_set__m), &maps_set__k, &maps_set__v); \
    maps_set__m->keys = maps_set__b.keys; \
    maps_set__m->vals = maps_set__b.vals; \
    (void)0; \
})

// maps_delete removes key from m. If key is not present, it does nothing.
#define maps_delete(m, key) ({ \
    __auto_type maps_delete__m = (m); \
    __typeof__(*maps_delete__m->keys) maps_delete__k = (key); \
    maps__delete(&maps_delete__m->raw, (maps__bufs){maps_delete__m->keys, maps_delete__m->vals}, \
                 maps__type_of(maps_delete__m), &maps_delete__k); \
})

// maps_clear removes all entries from m, keeping its allocated capacity for reuse.
#define maps_clear(m) maps__clear(&(m)->raw)

// maps_free releases the memory owned by m. Safe to call on a zero map or
// more than once.
#define maps_free(m) ({ \
    __auto_type maps_free__m = (m); \
    maps__free(&maps_free__m->raw, maps__type_of(maps_free__m)); \
    maps_free__m->keys = NULL; \
    maps_free__m->vals = NULL; \
    (void)0; \
})

// --- Iteration ---

// maps_iter iterates over the entries of a map in unspecified order:
//
//	maps_iter it = maps_range(&m);
//	while (maps_iter_next(&it)) {
//	    so_string k = maps_iter_key(&m, &it);
//	    so_int v = maps_iter_val(&m, &it);
//	}
//
// The map must not be modified or freed while iterating. Its fields are private.
typedef struct maps_iter {
    const maps__raw* raw;
    so_int idx;
} maps_iter;

// maps_range returns an iterator over the entries of m.
#define maps_range(m) ((maps_iter){.raw = &(m)->raw, .idx = -1})

// maps_iter_next advances it to the next entry and reports whether one was found.
bool maps_iter_next(maps_iter* it);

// maps_iter_key returns the key of the current entry.
#define maps_iter_key(m, it) ({ \
    __auto_type maps_ik__m = (m); \
    const maps_iter* maps_ik__it = (it); \
    so_assert(maps_ik__it->raw == &maps_ik__m->raw, "maps_iter_key: wrong map"); \
    so_assert(0 <= maps_ik__it->idx && maps_ik__it->idx < maps_ik__m->raw.cap && \
                  maps_ik__m->raw.hdib[maps_ik__it->idx] != 0, \
              "maps_iter_key: invalid iterator"); \
    maps_ik__m->keys[maps_ik__it->idx]; \
})

// maps_iter_val returns the value of the current entry.
#define maps_iter_val(m, it) ({ \
    __auto_type maps_iv__m = (m); \
    const maps_iter* maps_iv__it = (it); \
    so_assert(maps_iv__it->raw == &maps_iv__m->raw, "maps_iter_val: wrong map"); \
    so_assert(0 <= maps_iv__it->idx && maps_iv__it->idx < maps_iv__m->raw.cap && \
                  maps_iv__m->raw.hdib[maps_iv__it->idx] != 0, \
              "maps_iter_val: invalid iterator"); \
    maps_iv__m->vals[maps_iv__it->idx]; \
})

// --- Internals used by the macros ---

typedef struct maps__bufs {
    void* keys;
    void* vals;
} maps__bufs;

typedef struct maps__type {
    so_int key_size;
    so_int key_align;
    so_int val_size;
    so_int val_align;
} maps__type;

#define maps__type_of(m) \
    ((maps__type){ \
        .key_size = (so_int)sizeof(*(m)->keys), \
        .key_align = (so_int) __alignof__(*(m)->keys), \
        .val_size = (so_int)sizeof(*(m)->vals), \
        .val_align = (so_int) __alignof__(*(m)->vals), \
    })

maps__bufs maps__init(maps__raw* m, mem_allocator* a, so_int cap, maps__type t, maps_hash_func hash, maps_eq_func eq);
so_int maps__find(const maps__raw* m, const void* keys, so_int key_size, const void* key);
void maps__set(maps__raw* m, maps__bufs* bufs, maps__type t, void* key, void* val);
void maps__delete(maps__raw* m, maps__bufs bufs, maps__type t, const void* key);
void maps__clear(maps__raw* m);
void maps__free(maps__raw* m, maps__type t);

// Built-in key hash and equality functions.
uint64_t maps__hash_bool(const void* key, uint64_t seed);
uint64_t maps__hash_char(const void* key, uint64_t seed);
uint64_t maps__hash_schar(const void* key, uint64_t seed);
uint64_t maps__hash_uchar(const void* key, uint64_t seed);
uint64_t maps__hash_short(const void* key, uint64_t seed);
uint64_t maps__hash_ushort(const void* key, uint64_t seed);
uint64_t maps__hash_int(const void* key, uint64_t seed);
uint64_t maps__hash_uint(const void* key, uint64_t seed);
uint64_t maps__hash_long(const void* key, uint64_t seed);
uint64_t maps__hash_ulong(const void* key, uint64_t seed);
uint64_t maps__hash_llong(const void* key, uint64_t seed);
uint64_t maps__hash_ullong(const void* key, uint64_t seed);
uint64_t maps__hash_float(const void* key, uint64_t seed);
uint64_t maps__hash_double(const void* key, uint64_t seed);
uint64_t maps__hash_string(const void* key, uint64_t seed);
uint64_t maps__hash_ptr(const void* key, uint64_t seed);

bool maps__eq_bool(const void* a, const void* b);
bool maps__eq_char(const void* a, const void* b);
bool maps__eq_schar(const void* a, const void* b);
bool maps__eq_uchar(const void* a, const void* b);
bool maps__eq_short(const void* a, const void* b);
bool maps__eq_ushort(const void* a, const void* b);
bool maps__eq_int(const void* a, const void* b);
bool maps__eq_uint(const void* a, const void* b);
bool maps__eq_long(const void* a, const void* b);
bool maps__eq_ulong(const void* a, const void* b);
bool maps__eq_llong(const void* a, const void* b);
bool maps__eq_ullong(const void* a, const void* b);
bool maps__eq_float(const void* a, const void* b);
bool maps__eq_double(const void* a, const void* b);
bool maps__eq_string(const void* a, const void* b);
bool maps__eq_ptr(const void* a, const void* b);

#define maps__hash_func_for(T) \
    _Generic((T){0}, \
        bool: maps__hash_bool, \
        char: maps__hash_char, \
        signed char: maps__hash_schar, \
        unsigned char: maps__hash_uchar, \
        short: maps__hash_short, \
        unsigned short: maps__hash_ushort, \
        int: maps__hash_int, \
        unsigned int: maps__hash_uint, \
        long: maps__hash_long, \
        unsigned long: maps__hash_ulong, \
        long long: maps__hash_llong, \
        unsigned long long: maps__hash_ullong, \
        float: maps__hash_float, \
        double: maps__hash_double, \
        so_string: maps__hash_string, \
        void*: maps__hash_ptr, \
        const void*: maps__hash_ptr)

#define maps__eq_func_for(T) \
    _Generic((T){0}, \
        bool: maps__eq_bool, \
        char: maps__eq_char, \
        signed char: maps__eq_schar, \
        unsigned char: maps__eq_uchar, \
        short: maps__eq_short, \
        unsigned short: maps__eq_ushort, \
        int: maps__eq_int, \
        unsigned int: maps__eq_uint, \
        long: maps__eq_long, \
        unsigned long: maps__eq_ulong, \
        long long: maps__eq_llong, \
        unsigned long long: maps__eq_ullong, \
        float: maps__eq_float, \
        double: maps__eq_double, \
        so_string: maps__eq_string, \
        void*: maps__eq_ptr, \
        const void*: maps__eq_ptr)
