/* Step trace, part: path point conversions and their parent chains. */

/* ---- The path point's conversions (FR18, FR20) ---- */

/* FR18: the outer call open on this thread, for the conversion inside it (claimed and kept like st_live's
 * keys). */
static volatile LONG64 st_pt_keys[ST_LIVE], st_pt_open;
static uint32_t *st_pt_entries[ST_LIVE];
static uint32_t *st_pt_live(void) {
    if (!InterlockedCompareExchange64(&st_pt_open, 0, 0)) {
        return NULL;
    }
    const LONG64 key = (LONG64)GetCurrentThreadId() + 1;
    for (unsigned i = 0; i < ST_LIVE; i++) {
        const LONG64 k = st_pt_keys[i];
        if (k == key) {
            return st_pt_entries[i];
        }
        if (!k) {
            break;
        }
    }
    return NULL;
}
static int st_pt_live_begin(uint32_t *e, uint32_t **prior) {
    const LONG64 key = (LONG64)GetCurrentThreadId() + 1;
    for (unsigned i = 0; i < ST_LIVE; i++) {
        LONG64 k = st_pt_keys[i];
        if (!k && (k = InterlockedCompareExchange64(&st_pt_keys[i], key, 0)) == 0) {
            k = key;
        }
        if (k == key) {
            *prior = st_pt_entries[i];
            st_pt_entries[i] = e;
            InterlockedIncrement64(&st_pt_open);
            return (int)i;
        }
    }
    InterlockedIncrement64(&st_pt_no_slot);
    return -1;
}
static void st_pt_live_end(int i, uint32_t *prior) {
    if (i >= 0) {
        st_pt_entries[i] = prior;
        InterlockedAdd64(&st_pt_open, -1);
    }
}
/* The key of a runtime id / of the object at p (its runtime id at +8); 0 when none. */
static uint64_t st_runtime_key(uint64_t runtime) {
    unsigned klass = WORLD_KEY_NONE;
    return runtime ? world_identity_key(runtime, &klass) : 0;
}
static uint64_t st_object_key(const unsigned char *object) {
    uint64_t runtime = 0;
    return object && read_local(object + 8, &runtime, 8) ? st_runtime_key(runtime) : 0;
}
/* An object's controller bytes +0x00..+0x5f (0xff when unreadable) and its parent's key. */
static void st_pt_object(const unsigned char *object, uint32_t *controller, uint32_t *parent_key) {
    const unsigned char *c = NULL, *parent = NULL;
    uint64_t k = 0;
    if (!object || !read_local(object + ST_OBJ_CONTROLLER, &c, 8) || !c || !read_local(c, controller, 0x60)) {
        memset(controller, 0xff, 0x60);
    }
    if (object && read_local(object + ST_OBJ_PARENT, &parent, 8) && parent) {
        k = st_object_key(parent);
    }
    memcpy(parent_key, &k, 8);
}
typedef struct {
    int watched, live;
    uint32_t *prior;
    uint32_t e[ST_PT_WORDS];
} st_pt_ctx;
/* Before the outer converter call: 1 when the agent's ship is watched in the window (the entry begun), else
 * 0. */
static int st_pt_begin(st_pt_ctx *c, unsigned site, unsigned which, const unsigned char *agent,
                       const unsigned char *point, const unsigned char *frame, const unsigned char *a5,
                       const unsigned char *a6) {
    InterlockedIncrement64(&st_chain_hits[site]);
    const uint64_t tick = stats.issued;
    uint64_t key = 0, k = 0, runtime = 0;
    c->watched = -1;
    c->live = -1;
    c->prior = NULL;
    if (!stats.active || boot_phase != 3 || tick < st_from || tick > st_ticks ||
        (c->watched = st_agent_watched(agent, &key)) < 0) {
        return 0;
    }
    uint32_t *e = c->e;
    memset(c->e, 0, sizeof(c->e));
    e[0] = ST_PT_TAG;
    e[1] = (uint32_t)tick;
    e[2] = which;
    e[4] = GetCurrentThreadId() == ui_thread ? 0 : 1;
    uint32_t bank = 0xffffffffu;
    if (!read_local(ST_BANK_READ, &bank, 4)) {
        bank = 0xffffffffu;
    }
    e[5] = bank;
    memcpy(e + 6, &key, 8);
    e[23] = (uint32_t)c->watched + 1u; /* FR21: the slot, for the highway capture */
    if (point && read_local(point + ST_PT_REF, &runtime, 8)) {
        k = st_runtime_key(runtime);
    }
    memcpy(e + 8, &k, 8);
    k = st_object_key(frame);
    memcpy(e + 10, &k, 8);
    k = st_object_key(a5);
    memcpy(e + 12, &k, 8);
    k = st_object_key(a6);
    memcpy(e + 14, &k, 8);
    if (!point || !read_local(point, e + 24, 0x80)) {
        memset(e + 24, 0xff, 0x80);
    }
    st_fm_bank(agent, bank, 0, e + 152, 0x40);
    c->live = st_pt_live_begin(e, &c->prior);
    return 1;
}
/* After it: out, then the entry published complete. */
static void st_pt_end(st_pt_ctx *c, const void *out, uint32_t result) {
    st_pt_live_end(c->live, c->prior);
    uint32_t *e = c->e;
    const int w = c->watched;
    e[3] = result;
    if (!out || !read_local(out, e + 56, 0x40)) {
        memset(e + 56, 0xff, 0x40);
    }
    st_slot_lock(w);
    if (st_fm[w].pt_tick != e[1]) {
        st_fm[w].pt_tick = e[1];
        st_fm[w].pt_in_tick = 0;
    }
    e[18] = st_fm[w].pt_in_tick++;
    const uint32_t n = st_fm[w].pt_calls++;
    if (n < ST_PT_ENTRIES) {
        e[17] = n;
        memcpy(st_fm[w].path + n * ST_PT_WORDS, e, sizeof(c->e));
        InterlockedIncrement64(&st_pt_kept);
    }
    st_slot_unlock(w);
}
/* The conversion (out, velocity, &ref, &frame, flag): inside an open outer call on this thread, its first one
 * is recorded into that entry (before: the matrix and both objects; after: the matrix). *entry NULL: nothing
 * to do after. */
static void st_pt_conversion_take(const void *out, const void *ref, const void *frame, uint32_t **entry) {
    uint32_t *e = st_pt_live();
    *entry = NULL;
    if (!e || e[16]++) {
        return;
    }
    *entry = e;
    const unsigned char *r = NULL, *f = NULL;
    uint64_t k;
    if (!ref || !read_local(ref, &r, 8)) {
        r = NULL;
    }
    if (!frame || !read_local(frame, &f, 8)) {
        f = NULL;
    }
    k = st_object_key(r);
    memcpy(e + 19, &k, 8);
    k = st_object_key(f);
    memcpy(e + 21, &k, 8);
    if (!out || !read_local(out, e + 72, 0x40)) {
        memset(e + 72, 0xff, 0x40);
    }
    st_pt_object(r, e + 104, e + 168);
    st_pt_object(f, e + 128, e + 170);
    memcpy(e + ST_PT_SCRATCH, &r, 8);
    memcpy(e + ST_PT_SCRATCH + 2, &f, 8);
}
static void st_pt_conversion_begin(unsigned site, const void *out, const void *ref, const void *frame,
                                   uint32_t **entry) {
    InterlockedIncrement64(&st_chain_hits[site]);
    st_pt_conversion_take(out, ref, frame, entry);
}
/* FR20: each object of a parent chain from itself to its parent through the platform's hierarchy function, on
 * an identity matrix (16-byte aligned: Linux reads it with movaps), at most ST_PT_LEVELS. */
static void st_pt_levels(uint32_t *out, const unsigned char *object) {
    static const float identity[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (unsigned level = 0; level < ST_PT_LEVELS && object; level++) {
        uint32_t *l = out + level * ST_PT_LEVEL_WORDS;
        const unsigned char *parent = NULL;
        uintptr_t vtable = 0;
        uint64_t k = st_object_key(object);
        memcpy(l, &k, 8);
        if (read_local(object, &vtable, 8)) {
            l[3] = (uint32_t)(X4R(vtable));
        }
        if (!read_local(object + ST_OBJ_PARENT, &parent, 8) || !parent) {
            break;
        }
        struct {
            float m[16];
        } __attribute__((aligned(16))) local;
        memcpy(local.m, identity, sizeof(identity));
        ((st_hier_fn)(void *)ST_HIER)((void *)object, local.m, (void *)parent, 0);
        l[2] = 1;
        memcpy(l + 4, local.m, 0x40);
        InterlockedIncrement64(&st_pt_levels_probed);
        object = parent;
    }
}
static void st_pt_conversion_end(uint32_t *e, const void *out) {
    if (!e) {
        return;
    }
    if (!out || !read_local(out, e + 88, 0x40)) {
        memset(e + 88, 0xff, 0x40);
    }
    const unsigned char *r, *f;
    memcpy(&r, e + ST_PT_SCRATCH, 8);
    memcpy(&f, e + ST_PT_SCRATCH + 2, 8);
    memset(e + ST_PT_SCRATCH, 0, 16);
    st_pt_levels(e + ST_PT_REF_LEVELS, r);
    st_pt_levels(e + ST_PT_FRAME_LEVELS, f);
    InterlockedIncrement64(&st_pt_conversions);
}
/* FR20: the object path (Windows 0xe8d5ea, Linux 0x1432611): the hierarchy function itself converts the
 * object's own transform into the frame; it is the entry's conversion (no inner call). */
static void st_pt_object_call(unsigned site, unsigned which, void *object, void *mat, void *frame,
                              void *agent) {
    st_pt_ctx c;
    const int on = st_pt_begin(&c, site, which, agent, NULL, frame, NULL, NULL);
    uint32_t *e = NULL;
    if (on) {
        void *o = object, *f = frame;
        st_pt_conversion_take(mat, &o, &f, &e);
    }
    ((st_hier_fn)(void *)ST_HIER)(object, mat, frame, 0);
    if (on) {
        st_pt_conversion_end(e, mat);
        st_pt_end(&c, mat, 1);
    }
}
