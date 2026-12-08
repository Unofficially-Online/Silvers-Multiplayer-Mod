/* Step trace, part: the AI's create_position and get_safe_pos chain. */

/* ---- The AI position chain (FR25) ---- */

/* FR25: the gates the stubs leave (diagnostics/traces/step_chain_win.h, linux/gate_step_trace.h): the context
 * Value (the register the GetSafePos or the CreatePosition evaluation keeps it in) and the stack pointer at
 * the call, where its return address lies. Scripts run on the UI thread only; a gate is used only there and
 * only while that call is open. */
typedef struct {
    volatile uint64_t ctx, rsp;
} st_sp_gate_t;
static st_sp_gate_t st_sp_gate_gs __attribute__((aligned(16))), st_sp_gate_tr __attribute__((aligned(16)));
static void st_sp_gate_clear(void) {
    st_sp_gate_gs.ctx = st_sp_gate_gs.rsp = 0;
    st_sp_gate_tr.ctx = st_sp_gate_tr.rsp = 0;
}
#ifndef ST_SP_STACK_OK
#define ST_SP_STACK_OK(a) 1
#endif
/* A gate's context when it is open for a call made from here: the UI thread, its stack pointer above here
 * (this thread's stack: ST_SP_STACK_OK), holding one of the n return addresses (*which its index); NULL
 * otherwise. */
static const unsigned char *st_sp_gate_open(const st_sp_gate_t *g, const uintptr_t *returns, unsigned n,
                                            unsigned *which) {
    volatile unsigned char here = 0;
    const uintptr_t h = (uintptr_t)&here, rsp = (uintptr_t)g->rsp;
    const uint64_t ctx = g->ctx;
    uintptr_t ret = 0;
    *which = 0;
    if (GetCurrentThreadId() != ui_thread || !rsp || !ctx || rsp <= h || rsp - h > 0x400000u ||
        !ST_SP_STACK_OK(rsp) || !read_local((const void *)rsp, &ret, 8)) {
        return NULL;
    }
    for (unsigned i = 0; i < n; i++) {
        if (ret == returns[i]) {
            *which = i;
            return (const unsigned char *)(uintptr_t)ctx;
        }
    }
    return NULL;
}
/* The watched index of the ship whose AI script runs with the context Value ctx (tag 0x66: the AI context at
 * the payload less ST_SP_AI_VALUE, its entity at +ST_SP_ENTITY; the entity or an ancestor (+0x70), the first
 * watched), in the window, on the UI thread; the ship's key, the entity's key and the depth of the match. -1
 * otherwise. */
static int st_sp_watched(const unsigned char *ctx, uint64_t *key, uint64_t *entity_key, uint32_t *depth) {
    const uint64_t tick = stats.issued;
    uint32_t tag = 0;
    uint64_t payload = 0, runtime = 0;
    const unsigned char *object = NULL;
    *key = 0;
    *entity_key = 0;
    *depth = 0;
    if (!stats.active || boot_phase != 3 || tick < st_from || tick > st_ticks || !ctx ||
        GetCurrentThreadId() != ui_thread) {
        return -1;
    }
    if (!read_local(ctx, &tag, 4) || tag != 0x66 || !read_local(ctx + 8, &payload, 8) ||
        payload < 0x10000u + ST_SP_AI_VALUE) {
        return -1;
    }
    if (!read_local((const unsigned char *)(uintptr_t)(payload - ST_SP_AI_VALUE) + ST_SP_ENTITY, &object,
                    8) ||
        !object) {
        return -1;
    }
    if (read_local(object + 8, &runtime, 8)) {
        *entity_key = st_runtime_key(runtime);
    }
    for (uint32_t d = 0; d < ST_SP_DEPTH && object; d++) {
        unsigned klass = WORLD_KEY_NONE;
        const unsigned char *parent = NULL;
        if (!read_local(object + 8, &runtime, 8)) {
            return -1;
        }
        const uint64_t saved = runtime ? world_identity_key(runtime, &klass) : 0;
        if (saved && klass == WORLD_KEY_SAVED) {
            for (unsigned i = 0; i < st_id_count; i++) {
                if (st_ids[i] == saved) {
                    *key = saved;
                    *depth = d;
                    return (int)i;
                }
            }
        }
        if (!read_local(object + ST_OBJ_PARENT, &parent, 8) || parent == object) {
            return -1;
        }
        object = parent;
    }
    return -1;
}
static void st_sp_head(uint32_t *e, unsigned site, uint64_t key, uint64_t entity, uint32_t depth) {
    memset(e, 0, ST_PS_WORDS * 4u);
    e[0] = ST_SP_TAG;
    e[1] = (uint32_t)stats.issued;
    e[2] = GetCurrentThreadId() == ui_thread ? 0 : 1;
    e[3] = site;
    memcpy(e + 4, &key, 8);
    e[7] = depth;
    memcpy(e + 8, &entity, 8);
    e[10] = (uint32_t)InterlockedIncrement64(&st_sp_sequence);
    e[11] = ST_SP_LAYOUT;
}
/* Sites 0/1: the result Value the action stores (read before the store, which takes it over). */
static void st_sp_value(unsigned which, const unsigned char *ctx, const unsigned char *value) {
    uint64_t key, entity, payload = 0;
    uint32_t depth, tag = 0xffffffffu;
    const int w = st_sp_watched(ctx, &key, &entity, &depth);
    if (w < 0) {
        return;
    }
    uint32_t e[ST_PS_WORDS];
    st_sp_head(e, which, key, entity, depth);
    if (value && read_local(value, &tag, 4) && read_local(value + 8, &payload, 8)) {
        e[16] = tag;
        memcpy(e + 18, &payload, 8);
    } else {
        tag = 0xffffffffu;
        e[16] = tag;
    }
    if (tag != 0x63 || !payload || !read_local((const void *)(uintptr_t)(payload + 0x20), e + 20, 16)) {
        memset(e + 20, 0xff, 16);
    }
    st_ps_publish(w, e);
    InterlockedIncrement64(&st_sp_kept);
}
/* An object's first levels as FR20 probes them (st_pt_levels), at most levels of them. */
static void st_sp_levels(uint32_t *out, const unsigned char *object, unsigned levels) {
    static const float identity[16] = {0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    for (unsigned level = 0; level < levels && object; level++) {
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
        object = parent;
    }
}
/* Site 2: a transform inside the CreatePosition evaluation (the object, the matrix in/out, the ancestor, the
 * time). */
typedef struct {
    int w;
    uint32_t e[ST_PS_WORDS];
} st_sp_tr_ctx;
static int st_sp_tr_begin(st_sp_tr_ctx *c, const unsigned char *ctx, const unsigned char *self,
                          const void *mat, const unsigned char *ancestor, double time, uint32_t flag) {
    uint64_t key, entity, k;
    uint32_t depth;
    if ((c->w = st_sp_watched(ctx, &key, &entity, &depth)) < 0) {
        return 0;
    }
    uint32_t *e = c->e;
    st_sp_head(e, 2, key, entity, depth);
    k = st_object_key(self);
    memcpy(e + 16, &k, 8);
    k = st_object_key(ancestor);
    memcpy(e + 18, &k, 8);
    memcpy(e + 20, &time, 8);
    e[22] = flag;
    if (!mat || !read_local(mat, e + 24, 0x40)) {
        memset(e + 24, 0xff, 0x40);
    }
    return 1;
}
static void st_sp_tr_end(st_sp_tr_ctx *c, const void *mat, const unsigned char *self) {
    uint32_t *e = c->e;
    if (!mat || !read_local(mat, e + 40, 0x40)) {
        memset(e + 40, 0xff, 0x40);
    }
    st_sp_levels(e + 56, self, 2);
    st_ps_publish(c->w, e);
    InterlockedIncrement64(&st_sp_kept);
}
/* The solver (called through its entry hook): every call counted; inside an open GetSafePos gate of a watched
 * ship the capture (one at a time: the UI thread's) is kept whole in the ship's slot. */
typedef struct {
    int w;
    const float *p;
} st_sp_cap_ctx;
static uint32_t st_sp_cap_buf[ST_SP_WORDS];
static volatile LONG64 st_sp_cap_open;
static int st_sp_cap_begin(st_sp_cap_ctx *c, const uintptr_t *returns, unsigned n, const unsigned char *boxes,
                           const float *p, const float *dir, const float *move, uint32_t radius, uint32_t a5,
                           uint32_t yflag, uint32_t xflag, uint32_t a9, uint32_t a6, uintptr_t caller) {
    InterlockedIncrement64(&st_sp_solver);
    c->w = -1;
    c->p = p;
    unsigned gate = 0;
    const unsigned char *ctx = st_sp_gate_open(&st_sp_gate_gs, returns, n, &gate);
    if (!ctx) {
        return 0;
    }
    InterlockedIncrement64(&st_sp_gated);
    uint64_t key, entity;
    uint32_t depth;
    if ((c->w = st_sp_watched(ctx, &key, &entity, &depth)) < 0) {
        return 0;
    }
    if (InterlockedCompareExchange64(&st_sp_cap_open, 1, 0) != 0) {
        c->w = -1;
        return 0;
    }
    uint32_t *e = st_sp_cap_buf;
    memset(e, 0, sizeof(st_sp_cap_buf));
    e[0] = ST_SP_CAP_TAG;
    e[1] = (uint32_t)stats.issued;
    e[2] = 0;
    e[3] = gate;
    memcpy(e + 4, &key, 8);
    e[9] = ST_SP_LAYOUT;
    e[10] = (uint32_t)InterlockedIncrement64(&st_sp_sequence);
    e[11] = (uint32_t)(X4R(caller));
    if (!p || !read_local(p, e + 12, 16)) {
        memset(e + 12, 0xff, 16);
    }
    if (!dir || !read_local(dir, e + 20, 16)) {
        memset(e + 20, 0xff, 16);
    }
    if (!move || !read_local(move, e + 24, 16)) {
        memset(e + 24, 0xff, 16);
    }
    e[28] = radius;
    e[29] = a5;
    e[30] = yflag;
    e[31] = xflag;
    e[32] = a9;
    e[33] = a6;
    memcpy(e + 34, &entity, 8);
    e[36] = depth;
    uintptr_t b = 0, end = 0;
    if (boxes && read_local(boxes, &b, 8) && read_local(boxes + 8, &end, 8) && end >= b &&
        (end - b) % 0x70u == 0 && end - b <= 0x70u * 1000000u) {
        const uint32_t count = (uint32_t)((end - b) / 0x70u),
                       kept = count < ST_SP_BOXES ? count : ST_SP_BOXES;
        e[7] = count;
        e[8] = kept;
        if (kept && !read_local((const void *)b, e + ST_SP_BOX_FIRST, kept * 0x70u)) {
            memset(e + ST_SP_BOX_FIRST, 0xff, kept * 0x70u);
        }
    } else {
        e[7] = e[8] = 0xffffffffu;
    }
    return 1;
}
static void st_sp_cap_end(st_sp_cap_ctx *c) {
    uint32_t *e = st_sp_cap_buf;
    if (!c->p || !read_local(c->p, e + 16, 16)) {
        memset(e + 16, 0xff, 16);
    }
    st_slot_lock(c->w);
    const uint32_t n = st_fm[c->w].sp_calls++;
    if (n < ST_SP_CAPS) {
        e[6] = n;
        memcpy(st_fm[c->w].spcap + n * ST_SP_WORDS, e, ST_SP_WORDS * 4u);
        InterlockedIncrement64(&st_sp_caps);
    }
    st_slot_unlock(c->w);
    InterlockedExchange64(&st_sp_cap_open, 0);
}
