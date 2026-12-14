/* Step trace, part: the attitude chain: thread marks, builder and approach calls. */

/* ---- The attitude chain (FR8) ---- */

/* The record of the watched step running on this thread: thread keys are claimed in order and kept (X4's
 * threads are a fixed pool), each with the record it is inside. st_live_open counts the open ones, so other
 * ships' calls return at once. */
static volatile LONG64 st_live_keys[ST_LIVE], st_live_open;
static st_record_t *st_live_records[ST_LIVE];
static st_record_t *st_live(void) {
    if (!InterlockedCompareExchange64(&st_live_open, 0, 0)) {
        return NULL;
    }
    const LONG64 key = (LONG64)GetCurrentThreadId() + 1;
    for (unsigned i = 0; i < ST_LIVE; i++) {
        const LONG64 k = st_live_keys[i];
        if (k == key) {
            return st_live_records[i];
        }
        if (!k) {
            break;
        }
    }
    return NULL;
}
static int st_live_begin(st_record_t *r, st_record_t **prior) {
    const LONG64 key = (LONG64)GetCurrentThreadId() + 1;
    for (unsigned i = 0; i < ST_LIVE; i++) {
        LONG64 k = st_live_keys[i];
        if (!k && (k = InterlockedCompareExchange64(&st_live_keys[i], key, 0)) == 0) {
            k = key;
        }
        if (k == key) {
            *prior = st_live_records[i];
            st_live_records[i] = r;
            InterlockedIncrement64(&st_live_open);
            return (int)i;
        }
    }
    InterlockedIncrement64(&st_chain_no_slot);
    return -1;
}
static void st_live_end(int i, st_record_t *prior) {
    if (i >= 0) {
        st_live_records[i] = prior;
        InterlockedAdd64(&st_live_open, -1);
    }
}
static uint32_t st_bits(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}
/* The chain row's words: [0] ST_CHAIN_TAG; [1] builder calls, [2..4] its yaw, pitch, roll, [5..16] rows
 * +0x10..+0x3f after it, [17] dt and [18..20] the rates (Linux; 0 on Windows); then five slots of 7 words
 * from [21]: calls, in, target, rate, dt, period, out (0..2 Windows' approach helper for yaw, pitch, roll; 3
 * asinf of the current pitch, 4 asinf of the target pitch: in and out only). A slot keeps its first call in
 * the step and counts the rest. */
static void st_chain_call(unsigned site, unsigned slot, float in, float target, float rate, float dt,
                          float period, float out) {
    InterlockedIncrement64(&st_chain_hits[site]);
    st_record_t *r = st_live();
    if (!r || slot >= ST_CHAIN_SLOTS) {
        return;
    }
    uint32_t *w = r->chain + ST_CHAIN_HEAD + slot * 7u;
    if (!w[0]++) {
        w[1] = st_bits(in);
        w[2] = st_bits(target);
        w[3] = st_bits(rate);
        w[4] = st_bits(dt);
        w[5] = st_bits(period);
        w[6] = st_bits(out);
    }
    InterlockedIncrement64(&st_chain_recorded);
}
static void st_chain_builder(unsigned site, const unsigned char *rows, float yaw, float pitch, float roll,
                             const unsigned char *dt, const unsigned char *rates) {
    InterlockedIncrement64(&st_chain_hits[site]);
    st_record_t *r = st_live();
    if (!r) {
        return;
    }
    uint32_t *w = r->chain;
    if (!w[1]++) {
        w[2] = st_bits(yaw);
        w[3] = st_bits(pitch);
        w[4] = st_bits(roll);
        if (!rows || !read_local(rows, w + 5, 0x30)) {
            memset(w + 5, 0xff, 0x30);
        }
        if (dt && !read_local(dt, w + 17, 4)) {
            w[17] = 0xffffffffu;
        }
        if (rates && !read_local(rates, w + 18, 12)) {
            memset(w + 18, 0xff, 12);
        }
    }
    InterlockedIncrement64(&st_chain_recorded);
}
/* step_chain(): before arming; the reload's rerun once armed answers what was chosen. */
static int st_chain_want(void) {
    if (st_installed) {
        return (int)st_chain_wanted;
    }
    st_chain_wanted = 1;
    return 1;
}
