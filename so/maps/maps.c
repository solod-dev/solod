#include "so/bits/bits.h"
#include "so/maps/maps.h"
#include "so/rand/rand.h"

enum {
    min_cap = 16,
    dib_bits = 16,
    dib_mask = 0xFFFF,
};

static const uint64_t wyp0 = UINT64_C(0xa0761d6478bd642f);
static const uint64_t wyp1 = UINT64_C(0xe7037ed1a0b428db);
static const uint64_t wyp2 = UINT64_C(0x8ebc6af09c88c6e3);

// --- Hashing ---

static inline uint64_t wymum(uint64_t a, uint64_t b) {
#if defined(__SIZEOF_INT128__)
    __uint128_t r = (__uint128_t)a * b;
    return (uint64_t)(r >> 64) ^ (uint64_t)r;
#else
    uint64_t lo = 0;
    uint64_t hi = bits_mul64(a, b, &lo);
    return hi ^ lo;
#endif
}

static inline uint64_t wyr8(const so_byte* p) {
    uint64_t v = 0;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline uint64_t wyr4(const so_byte* p) {
    uint32_t v = 0;
    memcpy(&v, p, sizeof(v));
    return (uint64_t)v;
}

static inline uint64_t hash_u64(uint64_t x, uint64_t seed) {
    uint64_t a = wymum(x ^ seed, wyp0);
    return wymum(a ^ wyp1, wyp2);
}

uint64_t maps_hash(so_bytes p, uint64_t seed) {
    so_int len = p.len;
    seed = wymum(seed ^ wyp0, wyp1);
    uint64_t a = 0;
    uint64_t b = 0;
    if (len > 16) {
        for (so_int i = 0; i + 16 <= len; i += 16) {
            seed = wymum(wyr8(p.data + i) ^ wyp1, wyr8(p.data + i + 8) ^ seed);
        }
        a = wyr8(p.data + len - 16);
        b = wyr8(p.data + len - 8);
    } else if (len >= 4) {
        so_int mid = (len >> 3) << 2;
        a = (wyr4(p.data) << 32) | wyr4(p.data + mid);
        b = (wyr4(p.data + len - 4) << 32) | wyr4(p.data + len - 4 - mid);
    } else if (len > 0) {
        a = ((uint64_t)p.data[0] << 16) | ((uint64_t)p.data[len >> 1] << 8) | (uint64_t)p.data[len - 1];
    }
    return wymum(wyp1 ^ (uint64_t)len, wymum(a ^ wyp1, b ^ seed));
}

// --- Built-in key hash and equality ---

uint64_t maps__hash_bool(const void* key, uint64_t seed) {
    return hash_u64(*(const bool*)key ? 1 : 0, seed);
}
bool maps__eq_bool(const void* a, const void* b) {
    return *(const bool*)a == *(const bool*)b;
}

uint64_t maps__hash_char(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(unsigned char)(*(const char*)key), seed);
}
bool maps__eq_char(const void* a, const void* b) {
    return *(const char*)a == *(const char*)b;
}

uint64_t maps__hash_schar(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(unsigned char)(*(const signed char*)key), seed);
}
bool maps__eq_schar(const void* a, const void* b) {
    return *(const signed char*)a == *(const signed char*)b;
}

uint64_t maps__hash_uchar(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(*(const unsigned char*)key), seed);
}
bool maps__eq_uchar(const void* a, const void* b) {
    return *(const unsigned char*)a == *(const unsigned char*)b;
}

uint64_t maps__hash_short(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(unsigned short)(*(const short*)key), seed);
}
bool maps__eq_short(const void* a, const void* b) {
    return *(const short*)a == *(const short*)b;
}

uint64_t maps__hash_ushort(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(*(const unsigned short*)key), seed);
}
bool maps__eq_ushort(const void* a, const void* b) {
    return *(const unsigned short*)a == *(const unsigned short*)b;
}

uint64_t maps__hash_int(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(unsigned int)(*(const int*)key), seed);
}
bool maps__eq_int(const void* a, const void* b) {
    return *(const int*)a == *(const int*)b;
}

uint64_t maps__hash_uint(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(*(const unsigned int*)key), seed);
}
bool maps__eq_uint(const void* a, const void* b) {
    return *(const unsigned int*)a == *(const unsigned int*)b;
}

uint64_t maps__hash_long(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(unsigned long)(*(const long*)key), seed);
}
bool maps__eq_long(const void* a, const void* b) {
    return *(const long*)a == *(const long*)b;
}

uint64_t maps__hash_ulong(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(*(const unsigned long*)key), seed);
}
bool maps__eq_ulong(const void* a, const void* b) {
    return *(const unsigned long*)a == *(const unsigned long*)b;
}

uint64_t maps__hash_llong(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(unsigned long long)(*(const long long*)key), seed);
}
bool maps__eq_llong(const void* a, const void* b) {
    return *(const long long*)a == *(const long long*)b;
}

uint64_t maps__hash_ullong(const void* key, uint64_t seed) {
    return hash_u64((uint64_t)(*(const unsigned long long*)key), seed);
}
bool maps__eq_ullong(const void* a, const void* b) {
    return *(const unsigned long long*)a == *(const unsigned long long*)b;
}

uint64_t maps__hash_float(const void* key, uint64_t seed) {
    float v = *(const float*)key;
    if (v == 0.0f) v = 0.0f;  // normalize -0.0 to +0.0
    uint32_t bits = 0;
    memcpy(&bits, &v, sizeof(bits));
    return hash_u64((uint64_t)bits, seed);
}
bool maps__eq_float(const void* a, const void* b) {
    return *(const float*)a == *(const float*)b;
}

uint64_t maps__hash_double(const void* key, uint64_t seed) {
    double v = *(const double*)key;
    if (v == 0.0) v = 0.0;  // normalize -0.0 to +0.0
    uint64_t bits = 0;
    memcpy(&bits, &v, sizeof(bits));
    return hash_u64(bits, seed);
}
bool maps__eq_double(const void* a, const void* b) {
    return *(const double*)a == *(const double*)b;
}

uint64_t maps__hash_string(const void* key, uint64_t seed) {
    const so_string* s = key;
    return maps_hash(so_string_bytes(*s), seed);
}
bool maps__eq_string(const void* a, const void* b) {
    return so_string_eq(*(const so_string*)a, *(const so_string*)b);
}

uint64_t maps__hash_ptr(const void* key, uint64_t seed) {
    const void* p = NULL;
    memcpy(&p, key, sizeof(p));
    return hash_u64((uint64_t)(uintptr_t)p, seed);
}
bool maps__eq_ptr(const void* a, const void* b) {
    const void* pa = NULL;
    const void* pb = NULL;
    memcpy(&pa, a, sizeof(pa));
    memcpy(&pb, b, sizeof(pb));
    return pa == pb;
}

// --- Slab layout and helpers ---

typedef struct {
    so_int keys_off;
    so_int vals_off;
    so_int size;
    so_int align;
} slab_layout;

static so_int mul_checked(so_int a, so_int b) {
    if (b > 0 && a > PTRDIFF_MAX / b) {
        so_panic("maps: capacity overflow");
    }
    return a * b;
}

static so_int add_checked(so_int a, so_int b) {
    if (b > PTRDIFF_MAX - a) {
        so_panic("maps: capacity overflow");
    }
    return a + b;
}

static so_int align_up(so_int off, so_int align) {
    so_int rem = off & (align - 1);
    if (rem == 0) return off;
    return add_checked(off, align - rem);
}

static slab_layout compute_layout(so_int cap, maps__type t) {
    so_int hdib_size = mul_checked(cap, (so_int)sizeof(uint64_t));
    so_int keys_off = align_up(hdib_size, t.key_align);
    so_int keys_size = mul_checked(cap, t.key_size);
    so_int vals_off = align_up(add_checked(keys_off, keys_size), t.val_align);
    so_int vals_size = mul_checked(cap, t.val_size);
    so_int total = add_checked(vals_off, vals_size);
    so_int align = (so_int) _Alignof(uint64_t);
    if (t.key_align > align) align = t.key_align;
    if (t.val_align > align) align = t.val_align;
    return (slab_layout){
        .keys_off = keys_off,
        .vals_off = vals_off,
        .size = total,
        .align = align,
    };
}

static so_int cap_for_hint(so_int hint) {
    so_int cap = min_cap;
    while (cap - (cap >> 2) < hint) {
        if (cap > PTRDIFF_MAX / 2) {
            so_panic("maps: capacity overflow");
        }
        cap *= 2;
    }
    return cap;
}

static void swap_bytes(void* a, void* b, so_int size) {
    so_byte tmp[64];
    so_byte* pa = a;
    so_byte* pb = b;
    while (size > 0) {
        so_int n = size < so_countof(tmp) ? size : so_countof(tmp);
        memcpy(tmp, pa, (size_t)n);
        memcpy(pa, pb, (size_t)n);
        memcpy(pb, tmp, (size_t)n);
        pa += n;
        pb += n;
        size -= n;
    }
}

static maps__bufs alloc_slab(maps__raw* m, so_int cap, maps__type t) {
    slab_layout lay = compute_layout(cap, t);
    so_byte* base = mem_alloc(m->a, lay.size, lay.align);
    m->hdib = (uint64_t*)base;
    m->cap = cap;
    m->grow_at = cap - (cap >> 2);  // 75% load factor
    return (maps__bufs){
        .keys = base + lay.keys_off,
        .vals = base + lay.vals_off,
    };
}

// insert_unique places an entry known not to exist in the table (used by grow).
// key and val are mutable scratch buffers of size t.key_size and t.val_size.
static void insert_unique(maps__raw* m, maps__bufs bufs, maps__type t, uint64_t hash, void* key, void* val) {
    uint64_t mask = (uint64_t)(m->cap - 1);
    uint64_t ehdib = (hash << dib_bits) | 1;
    so_int i = (so_int)(hash & mask);
    so_byte* keys = bufs.keys;
    so_byte* vals = bufs.vals;
    for (;;) {
        uint64_t slot = m->hdib[i];
        if ((slot & dib_mask) == 0) {
            m->hdib[i] = ehdib;
            memcpy(keys + i * t.key_size, key, (size_t)t.key_size);
            memcpy(vals + i * t.val_size, val, (size_t)t.val_size);
            return;
        }
        if ((slot & dib_mask) < (ehdib & dib_mask)) {
            m->hdib[i] = ehdib;
            ehdib = slot;
            swap_bytes(keys + i * t.key_size, key, t.key_size);
            swap_bytes(vals + i * t.val_size, val, t.val_size);
        }
        if ((ehdib & dib_mask) == dib_mask) {
            so_panic("maps: probe distance overflow");
        }
        i = (so_int)(((uint64_t)i + 1) & mask);
        ehdib++;
    }
}

static void grow(maps__raw* m, maps__bufs* bufs, maps__type t) {
    if (m->cap == 0) {
        if (m->seed == 0) m->seed = rand_rand_uint64(rand_global());
        *bufs = alloc_slab(m, min_cap, t);
        return;
    }
    if (m->cap > PTRDIFF_MAX / 2) {
        so_panic("maps: capacity overflow");
    }
    so_int old_cap = m->cap;
    uint64_t* old_hdib = m->hdib;
    so_byte* old_keys = bufs->keys;
    so_byte* old_vals = bufs->vals;
    slab_layout old_lay = compute_layout(old_cap, t);

    *bufs = alloc_slab(m, old_cap * 2, t);
    for (so_int i = 0; i < old_cap; i++) {
        if (old_hdib[i] == 0) continue;
        uint64_t hash = old_hdib[i] >> dib_bits;
        insert_unique(m, *bufs, t, hash, old_keys + i * t.key_size, old_vals + i * t.val_size);
    }
    mem_free(m->a, old_hdib, old_lay.size, old_lay.align);
}

// --- Core table operations ---

maps__bufs maps__init(maps__raw* m, mem_allocator* a, so_int cap, maps__type t, maps_hash_func hash, maps_eq_func eq) {
    so_assert(a != NULL, "maps_new: null allocator");
    so_assert(cap >= 0, "maps_new: negative capacity");
    so_assert(hash != NULL, "maps_new: null hash function");
    so_assert(eq != NULL, "maps_new: null eq function");
    *m = (maps__raw){
        .a = a,
        .hash = hash,
        .eq = eq,
    };
    if (cap == 0) {
        return (maps__bufs){0};
    }
    m->seed = rand_rand_uint64(rand_global());
    return alloc_slab(m, cap_for_hint(cap), t);
}

so_int maps__find(const maps__raw* m, const void* keys, so_int key_size, const void* key) {
    if (m->len == 0) return -1;
    uint64_t hash = m->hash(key, m->seed) >> dib_bits;
    uint64_t mask = (uint64_t)(m->cap - 1);
    so_int i = (so_int)(hash & mask);
    const so_byte* kb = keys;
    uint64_t dist = 1;
    for (;;) {
        uint64_t slot = m->hdib[i];
        if ((slot & dib_mask) < dist) {
            return -1;
        }
        if ((slot >> dib_bits) == hash && m->eq(key, kb + i * key_size)) {
            return i;
        }
        i = (so_int)(((uint64_t)i + 1) & mask);
        dist++;
    }
}

void maps__set(maps__raw* m, maps__bufs* bufs, maps__type t, void* key, void* val) {
    if (m->a == NULL) {
        so_panic("maps: set on zero map");
    }
    if (m->cap == 0) {
        grow(m, bufs, t);
    }
    uint64_t hash = m->hash(key, m->seed) >> dib_bits;
    uint64_t mask = (uint64_t)(m->cap - 1);
    uint64_t ehdib = (hash << dib_bits) | 1;
    so_int i = (so_int)(hash & mask);
    so_byte* keys = bufs->keys;
    so_byte* vals = bufs->vals;
    for (;;) {
        uint64_t slot = m->hdib[i];
        uint64_t slot_dib = slot & dib_mask;
        uint64_t dist = ehdib & dib_mask;
        if (slot_dib < dist) {
            if (m->len >= m->grow_at) {
                grow(m, bufs, t);
                insert_unique(m, *bufs, t, hash, key, val);
                m->len++;
                return;
            }
            if (slot_dib == 0) {
                m->hdib[i] = ehdib;
                memcpy(keys + i * t.key_size, key, (size_t)t.key_size);
                memcpy(vals + i * t.val_size, val, (size_t)t.val_size);
                m->len++;
                return;
            }
            m->hdib[i] = ehdib;
            ehdib = slot;
            swap_bytes(keys + i * t.key_size, key, t.key_size);
            swap_bytes(vals + i * t.val_size, val, t.val_size);
            break;
        }
        if ((slot >> dib_bits) == hash && m->eq(key, keys + i * t.key_size)) {
            memcpy(vals + i * t.val_size, val, (size_t)t.val_size);
            return;
        }
        if (dist == dib_mask) {
            so_panic("maps: probe distance overflow");
        }
        i = (so_int)(((uint64_t)i + 1) & mask);
        ehdib++;
    }
    // Displaced an existing entry; finish Robin Hood shifting without eq checks.
    for (;;) {
        if ((ehdib & dib_mask) == dib_mask) {
            so_panic("maps: probe distance overflow");
        }
        i = (so_int)(((uint64_t)i + 1) & mask);
        ehdib++;
        uint64_t slot = m->hdib[i];
        if ((slot & dib_mask) == 0) {
            m->hdib[i] = ehdib;
            memcpy(keys + i * t.key_size, key, (size_t)t.key_size);
            memcpy(vals + i * t.val_size, val, (size_t)t.val_size);
            m->len++;
            return;
        }
        if ((slot & dib_mask) < (ehdib & dib_mask)) {
            m->hdib[i] = ehdib;
            ehdib = slot;
            swap_bytes(keys + i * t.key_size, key, t.key_size);
            swap_bytes(vals + i * t.val_size, val, t.val_size);
        }
    }
}

void maps__delete(maps__raw* m, maps__bufs bufs, maps__type t, const void* key) {
    if (m->len == 0) return;
    uint64_t hash = m->hash(key, m->seed) >> dib_bits;
    uint64_t mask = (uint64_t)(m->cap - 1);
    so_int i = (so_int)(hash & mask);
    so_byte* keys = bufs.keys;
    so_byte* vals = bufs.vals;
    uint64_t dist = 1;
    for (;;) {
        uint64_t slot = m->hdib[i];
        if ((slot & dib_mask) < dist) {
            return;
        }
        if ((slot >> dib_bits) == hash && m->eq(key, keys + i * t.key_size)) {
            for (;;) {
                so_int prev = i;
                i = (so_int)(((uint64_t)i + 1) & mask);
                if ((m->hdib[i] & dib_mask) <= 1) {
                    m->hdib[prev] = 0;
                    break;
                }
                m->hdib[prev] = m->hdib[i] - 1;
                memcpy(keys + prev * t.key_size, keys + i * t.key_size, (size_t)t.key_size);
                memcpy(vals + prev * t.val_size, vals + i * t.val_size, (size_t)t.val_size);
            }
            m->len--;
            return;
        }
        i = (so_int)(((uint64_t)i + 1) & mask);
        dist++;
    }
}

void maps__clear(maps__raw* m) {
    if (m->len == 0) return;
    memset(m->hdib, 0, (size_t)m->cap * sizeof(uint64_t));
    m->len = 0;
}

void maps__free(maps__raw* m, maps__type t) {
    if (m->hdib != NULL) {
        slab_layout lay = compute_layout(m->cap, t);
        mem_free(m->a, m->hdib, lay.size, lay.align);
    }
    m->hdib = NULL;
    m->len = 0;
    m->cap = 0;
    m->grow_at = 0;
}

bool maps_iter_next(maps_iter* it) {
    so_int i = it->idx + 1;
    so_int cap = it->raw->cap;
    while (i < cap) {
        if (it->raw->hdib[i] != 0) {
            it->idx = i;
            return true;
        }
        i++;
    }
    it->idx = cap;
    return false;
}
