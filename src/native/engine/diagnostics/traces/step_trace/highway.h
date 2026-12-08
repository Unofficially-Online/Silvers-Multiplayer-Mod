/* Step trace, part: the Highway's point map and banking. */

/* ---- The Highway's point map and banking (FR21) ---- */

/* FR21: the Highway's point map (platform: ST_HW_SLOT holding image+ST_HW_FN, st_hw_swap, ST_HW_SPLINE).
 * While it runs, the open path entry holds the capture's address at [ST_HW_OPEN] for the banking's call
 * sites. */
#define ST_HW_OPEN 176u
typedef void (*st_hw_fn)(void *, void *);
typedef float (*st_bank_fn)(void *, float);
static void *st_hw_native;
static unsigned st_hw_installed;
static int st_hw_swap(void *expected, void *value);
/* One memory block at *at: {address, bytes, 0, 0} then the bytes padded to 16; 0 when it does not fit or is
 * unreadable. */
static int st_hw_block(uint32_t *h, unsigned *at, const void *p, size_t bytes) {
    const unsigned words = 4u + (unsigned)(((bytes + 15u) & ~(size_t)15u) / 4u);
    if (!p || !bytes || *at + words > ST_HW_WORDS - 1u) {
        return 0;
    }
    uint32_t *b = h + *at;
    memset(b, 0, words * 4u);
    if (!read_local(p, b + 4, bytes)) {
        memset(b, 0, words * 4u);
        return 0;
    }
    const uint64_t a = (uint64_t)(uintptr_t)p;
    memcpy(b, &a, 8);
    b[2] = (uint32_t)bytes;
    *at += words;
    h[15]++;
    return 1;
}
/* The vector [begin, end) at object+offset, at most cap bytes and what still fits, whole units. */
static void st_hw_vector(uint32_t *h, unsigned *at, const unsigned char *object, unsigned offset, size_t cap,
                         size_t unit) {
    uint64_t v[2];
    if (!object || !read_local(object + offset, v, 16) || v[1] <= v[0] || v[1] - v[0] > 0x100000u) {
        return;
    }
    size_t n = (size_t)(v[1] - v[0]);
    const size_t room = (size_t)(ST_HW_WORDS - 1u - *at) * 4u;
    if (n > cap) {
        n = cap;
    }
    if (room < 16u + unit) {
        return;
    }
    if (n > room - 16u) {
        n = (room - 16u) / unit * unit;
    }
    st_hw_block(h, at, (const void *)(uintptr_t)v[0], n);
}
static void st_hw_memory(uint32_t *h, const unsigned char *hw) {
    if (!read_local(hw + ST_HW_BASE, h + 48, 0x140)) {
        memset(h + 48, 0xff, 0x140);
    }
    unsigned at = ST_HW_BLOCKS;
    const unsigned char *affine = NULL, *composite = NULL;
    if (!read_local(hw + ST_HW_SPLINE, &affine, 8) || !affine || !st_hw_block(h, &at, affine, 0x40)) {
        return;
    }
    st_hw_vector(h, &at, affine, 0x20, 0x100, 4);
    if (!read_local(affine + 0x10, &composite, 8) || !composite || !st_hw_block(h, &at, composite, 0x40)) {
        return;
    }
    st_hw_vector(h, &at, composite, 0x28, 0x100, 8);
    st_hw_vector(h, &at, composite, 0x10, 0x100000, 0xa0);
}
static void st_hw_transform(void *hw, void *mat) {
    InterlockedIncrement64(&st_hw_calls);
    const st_hw_fn native = (st_hw_fn)st_hw_native;
    uint32_t *e = st_pt_live();
    const int w = e && e[23] && e[23] <= ST_IDS ? (int)e[23] - 1 : -1;
    if (w < 0) {
        native(hw, mat);
        return;
    }
    uint32_t h[ST_HW_WORDS];
    memset(h, 0, sizeof(h));
    h[0] = ST_HW_TAG;
    h[1] = e[1];
    h[2] = e[4];
    h[3] = e[5];
    h[4] = e[6];
    h[5] = e[7];
    uint64_t k = (uint64_t)(uintptr_t)image;
    memcpy(h + 6, &k, 8);
    k = (uint64_t)(uintptr_t)hw;
    memcpy(h + 8, &k, 8);
    k = st_object_key((const unsigned char *)hw);
    memcpy(h + 10, &k, 8);
    if (!mat || !read_local(mat, h + 16, 0x40)) {
        memset(h + 16, 0xff, 0x40);
    }
    st_hw_memory(h, (const unsigned char *)hw);
    uint32_t *prior, *open = h;
    memcpy(&prior, e + ST_HW_OPEN, 8);
    memcpy(e + ST_HW_OPEN, &open, 8);
    native(hw, mat);
    memcpy(e + ST_HW_OPEN, &prior, 8);
    if (!mat || !read_local(mat, h + 32, 0x40)) {
        memset(h + 32, 0xff, 0x40);
    }
    st_slot_lock(w);
    if (!st_fm[w].hw_calls++) {
        memcpy(st_fm[w].hwcap, h, sizeof(h));
        InterlockedIncrement64(&st_hw_kept);
    }
    st_slot_unlock(w);
}
/* The banking's call sites: the original once; inside an open capture its first result is kept. */
static float st_hw_banking_call(unsigned site, void *native, void *hw, float t) {
    InterlockedIncrement64(&st_chain_hits[site]);
    const float r = ((st_bank_fn)native)(hw, t);
    uint32_t *e = st_pt_live(), *h = NULL;
    if (e) {
        memcpy(&h, e + ST_HW_OPEN, 8);
    }
    if (h) {
        if (!h[12]++) {
            memcpy(h + 13, &t, 4);
            memcpy(h + 14, &r, 4);
        }
        InterlockedIncrement64(&st_hw_banking);
    }
    return r;
}
/* With the chain, after SetTarget's slot: the Highway's slot must hold its map (and on Windows its bytes
 * their pin). */
static int st_hw_arm(void) {
    void *now = *(void *volatile *)(X4P(ST_HW_SLOT));
    if (now != (void *)(X4P(ST_HW_FN))) {
        return 0;
    }
#ifdef ST_HW_SHA
    if (!hash_ok(X4P(ST_HW_FN), ST_HW_SIZE, ST_HW_SHA)) {
        return 0;
    }
#endif
    if (!st_hw_swap(now, (void *)st_hw_transform)) {
        return 0;
    }
    st_hw_native = now;
    st_hw_installed = 1;
    return 1;
}
static void st_hw_restore(void) {
    if (st_hw_installed && st_hw_swap((void *)st_hw_transform, st_hw_native)) {
        st_hw_installed = 0;
    }
}
