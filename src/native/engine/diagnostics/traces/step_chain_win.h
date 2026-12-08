/* Step chain (Windows; diagnostic, off by default): the values along one ship's flight and pathing chain.
 * It swaps 33 call sites in X4's flight model, pathing, formation, highway and safe-position code to hooks.
 * Use it with the step trace when one ship's motion differs on two PCs, to find the first call that differs.
 * Turn on: native_gate_step_chain (needs native_gate_step_trace; build_native_gate_overlay.py --step-chain).
 * Limits: read-only; while armed, other modules' pins see X4's original bytes. Linux twin: gate_step_trace.h.
 * History: docs/native/history/step_chain_win.md */

/* How it works.
 * Each hooked call's rel32 lies inside one 16-byte line and is swapped to a stub on a page within reach.
 * A stub jumps to a C hook with the call's own signature, which calls the original and records around it.
 * Some stubs first put a register the hook needs (the agent, a gate record) where the hook reads it.
 * The register conventions of every site are in the history file. */

/* Entry points (declared in diagnostics/traces/step_trace.h, which owns the switch and the rows).
 *   st_chain_arm()                    step_trace.h st_arm, before the entry swap (UI thread)
 *   st_chain_owned()                  step_trace.h's status: every site still ours
 *   st_chain_restore()                step_trace.h's restore, at the stop
 *   st_chain_site_name(i)             step_trace.h's status: the site's name
 *   stc_overlaps, stc_unpatch_copy    core/gate.c fp_patch_overlaps, fp_patch_view: the original bytes
 *   stc_sp_route                      determinism/float/fp_redirect_win.h: routes the safe-position solver
 *   stc_* hooks                       called by X4 through the swapped calls */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_step_chain   diagnostic, off: needs native_gate_step_trace
 *   Status: the chain fields of step_trace.h's status row (chain=, chain_owned=, chain_hits=). */

/* ---- X4 sites: FR8, the Linear step's attitude block ---- */

/* The block and the approach helper are pinned; asinf and the rotation builder are reached as by any
 * caller. */
#define STC_BLOCK 0xeb379bu
#define STC_BLOCK_SIZE 0x17cu
#define STC_BLOCK_SHA "8b5ed48bfccb83af289c8355af8a4b322bf85952062b5ccd00543e32dca833aa"
#define STC_HELPER 0xeb1db0u
#define STC_HELPER_SIZE 0xafu
#define STC_HELPER_SHA "8ecad21ab6fae7289e6aee01ee801edab9d39753470e6ba98dd0ba7beaf744be"
#define STC_ASINF 0x1b43ce0u
#define STC_BUILDER 0x34bff0u

/* ---- X4 sites: FR17, the formation target ---- */

/* GetTargetPositionForWingMan, called by the agent's wrapper and one other caller; pinned with its
 * wrapper. */
#define STC_FM 0xe99d70u
#define STC_FM_SIZE 0xa95u
#define STC_FM_SHA "167ea3707c777eceb78653d1b7b4728b73e2c85b1a0513e956d8d6e95ba7435b"
#define STC_FM_WRAPPER 0xe8b990u
#define STC_FM_WRAPPER_SIZE 0xb8u
#define STC_FM_WRAPPER_SHA "a8f5feb887cc1e94b5f778f412f17ce1fdf853ad8d120650f0e6d8e226c18c6a"

/* ---- X4 sites: FR18 and FR20, the path point's conversions ---- */

/* FR18: UpdatePathing's conversion of the agent's first path point; the stub puts the agent in rcx. */
#define STC_PT 0xe8be60u
#define STC_PT_SIZE 0x520u
#define STC_PT_SHA "4c0e585c1be84586d171aa40f14ccdc0724bcf3167dc0be62eac7150fc95300e"
#define STC_PT_CONVERT 0xe8bd20u
#define STC_PT_CONVERT_SIZE 0x140u
#define STC_PT_CONVERT_SHA "f7a2196cf7a462cca42f404a629036eabd7122d790fbe97d9105ebce2490ba43"
#define STC_PT_CALLER 0xe8cef6u
#define STC_PT_CALLER_SIZE 0x5fu
#define STC_PT_CALLER_SHA "9daa93d1e96ae8227328d551d2e94fa768ea96934b45ff0e7fb184dab4f00789"
#define STC_PT_MATH 0xe8a4a0u
#define STC_PT_SITE 8u /* its stub: mov rcx,r15 first */
/* FR20: the other conversions in front of SetTarget, the object path and the path builder. The stubs of
 * the conversions pass the agent in r9. */
#define STC_PT_CALLER2 0xe8d4e1u
#define STC_PT_CALLER2_SIZE 0x1ffu
#define STC_PT_CALLER2_SHA "157aeede82a0a4db9300533e904b297d04b146b7be4ff361c882cffd911e67bc"
#define STC_HIER 0x3dde10u
#define STC_HIER_SIZE 0x811u
#define STC_HIER_SHA "3b757e4ac925248a081c1a675a3491b28a368289fb7434ced473c75dd073d0eb"
#define STC_PS 0xe86bb0u
#define STC_PS_SIZE 0x1140u
#define STC_PS_SHA "f9058c5168d815dbde0ae41dc46a62c378907fdd513a8f7c5cee58c711923ba0"
#define STC_PS_CALLER 0xeac470u
#define STC_PS_CALLER_SIZE 0x2du
#define STC_PS_CALLER_SHA "3288039193275ac5f7891794bc003f0d0a24f016f2c9d42ad3652cd78cd04acc"
#define STC_PS_SITE 14u

/* ---- X4 sites: FR21, the highway's banking and the wingmen's points ---- */

/* The highway's point map calls the banking; four helpers append, add, push, clear the wingmen's points. */
#define STC_HW_BANK 0x5f7520u
#define STC_HW_SITE 15u
static const struct {
    uint32_t rva, size;
    const char *sha;
} stc_pc_pins[5] = {
        {0x5f6480u, 0x592u, "534a95378e34c68c279998a60d78a4f3ca5574ba8379787de3c22651f65396d6"},
        {0xe89e40u, 0x8du, "4acf143b3200d1632cd984d9881f2a43a07d3d6786059c4dd0d8659821dbbc9e"},
        {0xe89ed0u, 0x40u, "b7312b7b79cb534eb7027a6cc05ac040dcef8e828de0101bc9995c975390a39a"},
        {0xe89f10u, 0x20u, "2db860614caf74423c8856c499d25f2b6b767a6f8f698a716be77dc384505437"},
        {0xe8afd0u, 0x30u, "312848c6c4a9ec93f8ff492cb384ced664cbd75c5e02ad00c6839901e9b8ab44"},
};

/* ---- X4 sites: FR24, where pending points are created ---- */

/* The order queue's copy of the point, and the formation propagation's finish of a wingman's point. */
#define STC_OC_Q_SITE 26u
#define STC_OC_FM_SITE 27u
static const struct {
    uint32_t rva, size;
    const char *sha;
} stc_oc_pins[4] = {
        {0xeadf30u, 0x8eu, "5b340dfed542b9b2deed1aee352bfe20627adebd7d33ab4a8d1bd45c684d30c7"},
        {0xeaa6f0u, 0x6du, "3585026bc4afdb07fa3d1af3488c353d92cf47ec4da0da825cdab13fb5c33c6d"},
        {0xe99950u, 0x41du, "6506eb284dadbee28369fd0ac239247762354dd0f2f028391aa9e2738be665b7"},
        {0xeaa980u, 0x202u, "852c64f8a3a26286d79d736f680c0d34ea571479e47d59deb60c017eaa7fabc0"},
};

/* ---- X4 sites: FR25, the AI position chain ---- */

/* The create_position and get_safe_pos results, the object's transform, the safe-position solver's entry. */
#define STC_SP_CV_SITE 28u
#define STC_SP_GV_SITE 29u
#define STC_SP_TR_SITE 30u
#define STC_SP_GZ_SITE 31u
#define STC_SP_GC_SITE 32u
#define STC_SP_SOLVER 0x14e4320u
#define STC_SP_SOLVER_RESUME 0x14e4327u
static const unsigned char stc_sp_entry_original[5] = {0x48, 0x8b, 0xc4, 0x48, 0x89};
static const struct {
    uint32_t rva, size;
    const char *sha;
} stc_sp_pins[6] = {
        {0xbe0ba0u, 0x118u, "9d94310ae24fd08d72280562248f875c499ede1630badd8987e399ba237170d3"},
        {0xbe2320u, 0xe2u, "a1633b66afd1a2d3b9eebf5dedb92fb020a5e91f9b772921531f9184ad0f80ff"},
        {0xc6f7b0u, 0x49du, "a0fec7baeee30e27c4cd03b5eff1a8524190868e881bd2264707d7b136bfa782"},
        {0x3db8a0u, 0x465u, "6e28847e1ab6eb2e206ec564645b32dee94a0fdd2eefe0884bdedad46da1ad90"},
        {0xc72380u, 0xde0u, "e5a9077b31bf996cbea45c65aa59f755062fb4062ea7deb301f4dfae0cbf1419"},
        {0x14e4320u, 0x567u, "20b7ad8293e574399b0f9478be79216349b1981a9c1a4faf7a9e4808153dde07"},
};
/* The gates' return addresses (absolute; set when armed, tests may point them at their own callers). */
static uintptr_t stc_sp_tr_ret[1], stc_sp_gs_ret[2];

/* ---- The 33 call sites ---- */

static const struct {
    uint32_t site, target;
    const char *name;
} stc_sites[ST_CHAIN_SITE_COUNT] = {
        {0xeb37ff, STC_ASINF, "asin_cur"},
        {0xeb386f, STC_HELPER, "yaw"},
        {0xeb3892, STC_ASINF, "asin_target"},
        {0xeb38b5, STC_HELPER, "pitch"},
        {0xeb38f2, STC_HELPER, "roll"},
        {0xeb3912, STC_BUILDER, "builder"},
        {0xe8ba17, STC_FM, "fm_agent"},
        {0xe9a977, STC_FM, "fm_other"},
        {0xe8cf11, STC_PT, "pt"},
        {0xe8bdeb, STC_PT_MATH, "pt_conv"},
        {0xe8d502, STC_PT_CONVERT, "pt_w1"},
        {0xe8d60f, STC_PT_CONVERT, "pt_w2"},
        {0xe8d6bc, STC_PT_CONVERT, "pt_w3"},
        {0xe8d5ea, STC_HIER, "pt_obj"},
        {0xeac498, STC_PS, "pathset"},
        {0x5f6643, STC_HW_BANK, "hw_bank"},
        {0xe95f7e, 0xe89e40, "pc_add"},
        {0xe9acd0, 0xe8afd0, "pc_add2"},
        {0xe8ef47, 0xe89ed0, "pc_vec"},
        {0xe8ddc4, 0xe89f10, "pc_clr1"},
        {0xe8deac, 0xe89f10, "pc_clr2"},
        {0xe8df92, 0xe89f10, "pc_clr3"},
        {0xe8f60d, 0xe89f10, "pc_clr4"},
        {0xe90152, 0xe89f10, "pc_clr5"},
        {0xe9acbc, 0xe89f10, "pc_clr6"},
        {0xeb79ae, 0xe89f10, "pc_clr7"},
        {0xeadf86, 0xeaa6f0, "oc_q"},
        {0xe99ce9, 0xeaa980, "oc_fm"},
        {0xbe0c86, 0xcc6710, "sp_cv"},
        {0xbe23aa, 0xcc6710, "sp_gv"},
        {0xc6fb48, 0x3db8a0, "sp_tr"},
        {0xc72e84, 0x835b80, "sp_gz"},
        {0xc72f89, 0x786d10, "sp_gc"},
};
/* Stubs: the first eight 0x10 apart, the others 0x20 apart from 0x80; then the solver's entry stub and its
 * trampoline, 0x20 each. */
#define STC_SP_ENTRY_STUB (0x80u + 0x20u * (ST_CHAIN_SITE_COUNT - 8u))
#define STC_SP_TRAMP (STC_SP_ENTRY_STUB + 0x20u)
#define STC_CODE_BYTES (STC_SP_TRAMP + 0x20u)
static unsigned stc_stub(unsigned i) {
    return i < 8u ? 0x10u * i : 0x80u + 0x20u * (i - 8u);
}
static const char *st_chain_site_name(unsigned i) {
    return i < ST_CHAIN_SITE_COUNT ? stc_sites[i].name : "?";
}
/* The stub page, the sites swapped (bit i), and the solver's entry jump: UI thread at arming and restore. */
static unsigned char *stc_page;
static uint64_t stc_done;
static unsigned stc_sp_entry_done; /* FR25: the solver's entry jump */

/* ---- Hooks: FR8 and FR17 ---- */

typedef void (*stc_approach_fn)(float *, float, float, float, float);
typedef float (*stc_asin_fn)(float);
typedef void (*stc_builder_fn)(void *, float, float, float);
static void stc_approach(unsigned site, unsigned slot, float *angle, float target, float rate, float dt,
                         float period) {
    const float in = *angle;
    ((stc_approach_fn)(void *)(X4P(STC_HELPER)))(angle, target, rate, dt, period);
    st_chain_call(site, slot, in, target, rate, dt, period, *angle);
}
static void stc_yaw(float *a, float t, float r, float dt, float p) {
    stc_approach(1, 0, a, t, r, dt, p);
}
static void stc_pitch(float *a, float t, float r, float dt, float p) {
    stc_approach(3, 1, a, t, r, dt, p);
}
static void stc_roll(float *a, float t, float r, float dt, float p) {
    stc_approach(4, 2, a, t, r, dt, p);
}
static float stc_asin_cur(float x) {
    const float y = ((stc_asin_fn)(void *)(X4P(STC_ASINF)))(x);
    st_chain_call(0, 3, x, 0.0f, 0.0f, 0.0f, 0.0f, y);
    return y;
}
static float stc_asin_target(float x) {
    const float y = ((stc_asin_fn)(void *)(X4P(STC_ASINF)))(x);
    st_chain_call(2, 4, x, 0.0f, 0.0f, 0.0f, 0.0f, y);
    return y;
}
static void stc_builder(void *bank, float yaw, float pitch, float roll) {
    ((stc_builder_fn)(void *)(X4P(STC_BUILDER)))(bank, yaw, pitch, roll);
    st_chain_builder(5, (const unsigned char *)bank + 0x10, yaw, pitch, roll, NULL, NULL);
}
static uint64_t stc_fm_agent(void *f, void *out, uint64_t index, double time) {
    return st_fm_call(6, 0, X4P(STC_FM), f, out, index, time);
}
static uint64_t stc_fm_other(void *f, void *out, uint64_t index, double time) {
    return st_fm_call(7, 1, X4P(STC_FM), f, out, index, time);
}

/* ---- Hooks: FR18 and FR20 ---- */

/* FR18: the converter with the agent in rcx (from the stub); the original gets the same six arguments. */
typedef uint64_t (*stc_pt_fn)(void *, void *, void *, void *, void *, void *);
typedef uint64_t (*stc_pt_math_fn)(void *, void *, void *, void *, uint64_t);
static uint64_t stc_pt(void *agent, void *out, void *point, void *frame, void *a5, void *a6) {
    st_pt_ctx c;
    const int on = st_pt_begin(&c, 8, 0, agent, point, frame, a5, a6);
    const uint64_t result = ((stc_pt_fn)(void *)(X4P(STC_PT)))(agent, out, point, frame, a5, a6);
    if (on) {
        st_pt_end(&c, out, (uint32_t)(result & 0xff));
    }
    return result;
}
static uint64_t stc_pt_conv(void *out, void *velocity, void *ref, void *frame, uint64_t flag) {
    uint32_t *e;
    st_pt_conversion_begin(9, out, ref, frame, &e);
    const uint64_t result = ((stc_pt_math_fn)(void *)(X4P(STC_PT_MATH)))(out, velocity, ref, frame, flag);
    st_pt_conversion_end(e, out);
    return result;
}
/* FR20: the converter with the agent in r9 (from the stub), the original called with its three arguments. */
typedef void *(*stc_convert_fn)(void *, void *, void *);
static void *stc_pt_frame(unsigned site, unsigned which, void *out, void *point, void *frame, void *agent) {
    st_pt_ctx c;
    const int on = st_pt_begin(&c, site, which, agent, point, frame, NULL, NULL);
    void *result = ((stc_convert_fn)(void *)(X4P(STC_PT_CONVERT)))(out, point, frame);
    if (on) {
        st_pt_end(&c, out, 1);
    }
    return result;
}
static void *stc_pt_w1(void *out, void *point, void *frame, void *agent) {
    return stc_pt_frame(10, 1, out, point, frame, agent);
}
static void *stc_pt_w2(void *out, void *point, void *frame, void *agent) {
    return stc_pt_frame(11, 2, out, point, frame, agent);
}
static void *stc_pt_w3(void *out, void *point, void *frame, void *agent) {
    return stc_pt_frame(12, 3, out, point, frame, agent);
}
static void stc_pt_obj(void *object, void *mat, void *frame, void *agent) {
    st_pt_object_call(13, 4, object, mat, frame, agent);
}
/* FR20/FR21: the call stack from the hook into e[8..39] (return addresses less the image base). */
static void stc_stack(uint32_t *e) {
    void *frames[ST_PS_FRAMES];
    const unsigned n = unwind_capture(0, ST_PS_FRAMES, frames, NULL);
    e[7] = n;
    for (unsigned i = 0; i < ST_PS_FRAMES; i++) {
        const uintptr_t f = i < n ? (uintptr_t)frames[i] : 0;
        e[8 + i] = i >= n                                         ? 0xffffffffu
                   : f >= (uintptr_t)image && X4R(f) < 0x6fa9000u ? (uint32_t)(X4R(f))
                                                                  : 0xfffffffeu;
    }
}

/* ---- Hooks: FR21, FR24, FR25 and the path builder ---- */

/* FR21: the banking, and the wingmen's point calls (the original once, same arguments and result). */
static float stc_hw_bank(void *hw, float t) {
    return st_hw_banking_call(STC_HW_SITE, X4P(STC_HW_BANK), hw, t);
}
typedef uint64_t (*stc_any_fn)(void *, void *, void *, void *, void *, void *);
/* The agent of site which's call (1 pc_add: rcx; 2 pc_add2: rdx; 3 pc_vec: rcx = the agent's current points
 * vector +0x6a8; 4..10 pc_clr: rcx) and the point it adds (pc_add, pc_vec: rdx, 0x90 bytes; pc_add2: r8,
 * 0x40), or NULL. */
static const unsigned char *stc_pc_agent(unsigned which, void *a1, void *a2, void *a3,
                                         const unsigned char **point, unsigned *point_size) {
    *point = NULL;
    *point_size = 0;
    switch (which) {
        case 1:
            *point = a2;
            *point_size = 0x90u;
            return a1;
        case 2:
            *point = a3;
            *point_size = 0x40u;
            return a2;
        case 3:
            *point = a2;
            *point_size = 0x90u;
            return (uintptr_t)a1 > ST_AGENT_POINT ? (const unsigned char *)a1 - ST_AGENT_POINT : NULL;
        default:
            return a1;
    }
}
static uint64_t stc_point(unsigned site, unsigned which, void *a1, void *a2, void *a3, void *a4, void *a5,
                          void *a6) {
    InterlockedIncrement64(&st_chain_hits[site]);
    const stc_any_fn native = (stc_any_fn)(void *)(X4P(stc_sites[site].target));
    const uint64_t tick = stats.issued;
    uint64_t key = 0;
    int w = -1;
    const unsigned char *agent = NULL, *point = NULL;
    unsigned point_size = 0;
    if (stats.active && boot_phase == 3 && tick >= st_from && tick <= st_ticks) {
        agent = stc_pc_agent(which, a1, a2, a3, &point, &point_size);
        if ((uintptr_t)agent > 0x10000u) {
            w = st_agent_watched(agent, &key);
        }
    }
    if (w < 0) {
        return native(a1, a2, a3, a4, a5, a6);
    }
    uint32_t e[ST_PS_WORDS];
    memset(e, 0, sizeof(e));
    e[0] = ST_PC_TAG;
    e[1] = (uint32_t)tick;
    e[2] = GetCurrentThreadId() == ui_thread ? 0 : 1;
    e[3] = which;
    memcpy(e + 4, &key, 8);
    stc_stack(e);
    const unsigned char *pending = NULL, *end = NULL, *begin = NULL;
    if (!read_local(agent + 0x6c0, e + 40, 24)) {
        memset(e + 40, 0xff, 24);
    }
    if (!read_local(agent + ST_AGENT_POINT, e + 46, 24)) {
        memset(e + 46, 0xff, 24);
    }
    if (!read_local(agent + 0x6c0, &pending, 8) || !pending || !read_local(pending, e + 52, 0x90)) {
        memset(e + 52, 0xff, 0x90);
    }
    if (point_size && (!point || !read_local(point, e + 88, point_size))) {
        memset(e + 88, 0xff, point_size);
    }
    const unsigned char *before = st_ps_point(agent, e + 168);
    const uint64_t result = native(a1, a2, a3, a4, a5, a6);
    const unsigned char *after = st_ps_point(agent, e + 200);
    e[232] = before != after;
    /* FR22: the current points' header after the call and their last point (0x90 bytes; 0xff when none). */
    if (!read_local(agent + ST_AGENT_POINT, e + 234, 24)) {
        memset(e + 234, 0xff, 24);
    }
    if (!read_local(agent + ST_AGENT_POINT, &begin, 8) || !read_local(agent + ST_AGENT_POINT + 8, &end, 8) ||
        !begin || end < begin + 0x90 || !read_local(end - 0x90, e + 124, 0x90)) {
        memset(e + 124, 0xff, 0x90);
    }
    st_ps_publish(w, e);
    InterlockedIncrement64(&st_pc_kept);
    return result;
}
#define STC_PC(i, which)                                                              \
    static uint64_t stc_pc##i(void *a, void *b, void *c, void *d, void *e, void *f) { \
        return stc_point(i, which, a, b, c, d, e, f);                                 \
    }
STC_PC(16, 1)
STC_PC(17, 2)
STC_PC(18, 3)
STC_PC(19, 4)
STC_PC(20, 5)
STC_PC(21, 6)
STC_PC(22, 7)
STC_PC(23, 8)
STC_PC(24, 9)
STC_PC(25, 10)
/* FR24: the creations (the original once, then the entry for a watched ship). */
typedef void *(*stc_copy_fn)(void *, const void *);
static void *stc_oc_q(void *order_point, const void *point, uint64_t ship, uint64_t issuer) {
    InterlockedIncrement64(&st_chain_hits[STC_OC_Q_SITE]);
    void *r = ((stc_copy_fn)(void *)(X4P(stc_sites[STC_OC_Q_SITE].target)))(order_point, point);
    uint64_t key;
    const int w = st_oc_watched(ship, &key);
    if (w >= 0) {
        uint32_t st[40];
        stc_stack(st);
        st_oc_note(w, key, 0, (const unsigned char *)order_point, issuer, NULL, NULL, st + 7, 0);
    }
    return r;
}
static void *stc_oc_fm(void *order_point, const void *tmpl, uint64_t ship, const unsigned char *frame) {
    InterlockedIncrement64(&st_chain_hits[STC_OC_FM_SITE]);
    void *r = ((stc_copy_fn)(void *)(X4P(stc_sites[STC_OC_FM_SITE].target)))(order_point, tmpl);
    uint64_t key;
    const int w = st_oc_watched(ship, &key);
    if (w >= 0) {
        uint32_t st[40];
        stc_stack(st);
        const unsigned char *leader = NULL;
        if (!frame || !read_local(frame + 0x208, &leader, 8)) {
            leader = NULL;
        }
        st_oc_note(w, key, 1, (const unsigned char *)order_point, 0, frame ? frame + 0x30 : NULL, leader,
                   st + 7, 0);
    }
    return r;
}
/* FR25: the results as the actions store them (the original once), the transform with its gate, the
 * solver. */
typedef uint64_t (*stc_setvar_fn)(void *, void *, void *, void *);
static uint64_t stc_sp_set(unsigned site, unsigned which, void *var, void *ctx, void *name, void *value) {
    InterlockedIncrement64(&st_chain_hits[site]);
    st_sp_value(which, (const unsigned char *)ctx, (const unsigned char *)value);
    return ((stc_setvar_fn)(void *)(X4P(stc_sites[site].target)))(var, ctx, name, value);
}
static uint64_t stc_sp_cv(void *a, void *b, void *c, void *d) {
    return stc_sp_set(STC_SP_CV_SITE, 0, a, b, c, d);
}
static uint64_t stc_sp_gv(void *a, void *b, void *c, void *d) {
    return stc_sp_set(STC_SP_GV_SITE, 1, a, b, c, d);
}
typedef void (*stc_tr_fn)(void *, void *, double, void *, uint64_t);
static void stc_sp_tr(void *self, void *mat, double time, void *anc, uint64_t flag) {
    InterlockedIncrement64(&st_chain_hits[STC_SP_TR_SITE]);
    unsigned which;
    const unsigned char *ctx = st_sp_gate_open(&st_sp_gate_tr, stc_sp_tr_ret, 1, &which);
    st_sp_tr_ctx c;
    const int on = ctx ? st_sp_tr_begin(&c, ctx, self, mat, anc, time, (uint32_t)(flag & 0xff)) : 0;
    ((stc_tr_fn)(void *)(X4P(stc_sites[STC_SP_TR_SITE].target)))(self, mat, time, anc, flag);
    if (on) {
        st_sp_tr_end(&c, mat, self);
    }
}
typedef uint64_t (*stc_solver_fn)(void *, float *, float, float *, float, uint64_t, uint64_t, float *, float);
/* The fp redirect's solver (determinism/float/fp_redirect_win.h fsp_arm) while armed; NULL: X4's own. */
static stc_solver_fn volatile stc_sp_route;
static uint64_t stc_sp_solver(void *boxes, float *p, float radius, float *dir, float a5, uint64_t a6,
                              uint64_t a7, float *move, float a9) {
    st_sp_cap_ctx c;
    const int on = st_sp_cap_begin(&c, stc_sp_gs_ret, 2, boxes, p, dir, move, st_bits(radius), st_bits(a5),
                                   (uint32_t)(a7 & 0xff), 0xffffffffu, st_bits(a9), (uint32_t)a6,
                                   (uintptr_t)__builtin_return_address(0));
    const stc_solver_fn route = stc_sp_route;
    const uint64_t r = (route ? route : (stc_solver_fn)(void *)(stc_page + STC_SP_TRAMP))(
            boxes, p, radius, dir, a5, a6, a7, move, a9);
    if (on) {
        st_sp_cap_end(&c);
    }
    return r;
}
/* FR20: the path builder; for a watched agent the call stack, the description and the first point around
 * it. */
typedef uint64_t (*stc_ps_fn)(void *, void *, void *, void *);
static uint64_t stc_pathset(void *agent, void *desc, void *a3, void *a4) {
    InterlockedIncrement64(&st_chain_hits[STC_PS_SITE]);
    const stc_ps_fn native = (stc_ps_fn)(void *)(X4P(STC_PS));
    const uint64_t tick = stats.issued;
    uint64_t key = 0;
    int w = -1;
    if (!stats.active || boot_phase != 3 || tick < st_from || tick > st_ticks ||
        (w = st_agent_watched(agent, &key)) < 0) {
        return native(agent, desc, a3, a4);
    }
    uint32_t e[ST_PS_WORDS];
    memset(e, 0, sizeof(e));
    e[0] = ST_PS_TAG;
    e[1] = (uint32_t)tick;
    e[2] = GetCurrentThreadId() == ui_thread ? 0 : 1;
    memcpy(e + 4, &key, 8);
    stc_stack(e);
    if (!desc || !read_local(desc, e + 40, 0x200)) {
        memset(e + 40, 0xff, 0x200);
    }
    const unsigned char *before = st_ps_point(agent, e + 168);
    const uint64_t result = native(agent, desc, a3, a4);
    const unsigned char *after = st_ps_point(agent, e + 200);
    e[3] = (uint32_t)result;
    e[232] = before != after;
    st_ps_publish(w, e);
    return result;
}

/* ---- Stub code ---- */

/* Site i's hook; FR25's gate stubs at 31 and 32 go on to the original. */
static void *stc_hook(unsigned i) {
    switch (i) {
        case 0:
            return (void *)stc_asin_cur;
        case 1:
            return (void *)stc_yaw;
        case 2:
            return (void *)stc_asin_target;
        case 3:
            return (void *)stc_pitch;
        case 4:
            return (void *)stc_roll;
        case 5:
            return (void *)stc_builder;
        case 6:
            return (void *)stc_fm_agent;
        case 7:
            return (void *)stc_fm_other;
        case 8:
            return (void *)stc_pt;
        case 9:
            return (void *)stc_pt_conv;
        case 10:
            return (void *)stc_pt_w1;
        case 11:
            return (void *)stc_pt_w2;
        case 12:
            return (void *)stc_pt_w3;
        case 13:
            return (void *)stc_pt_obj;
        case 14:
            return (void *)stc_pathset;
        case 15:
            return (void *)stc_hw_bank;
        case 16:
            return (void *)stc_pc16;
        case 17:
            return (void *)stc_pc17;
        case 18:
            return (void *)stc_pc18;
        case 19:
            return (void *)stc_pc19;
        case 20:
            return (void *)stc_pc20;
        case 21:
            return (void *)stc_pc21;
        case 22:
            return (void *)stc_pc22;
        case 23:
            return (void *)stc_pc23;
        case 24:
            return (void *)stc_pc24;
        case 25:
            return (void *)stc_pc25;
        case 26:
            return (void *)stc_oc_q;
        case 27:
            return (void *)stc_oc_fm;
        case 28:
            return (void *)stc_sp_cv;
        case 29:
            return (void *)stc_sp_gv;
        case 30:
            return (void *)stc_sp_tr;
        default:
            return (void *)(X4P(stc_sites[i].target)); /* FR25's gates go on to the original */
    }
}
/* Stub i at page+stc_stub(i): a jump to its hook, some with a register move or a gate record first. */
static void stc_write_code(unsigned char *p) {
    memset(p, 0xcc, STC_CODE_BYTES);
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0}, agent[3] = {0x4c, 0x89, 0xf9},
                                   agent9[3] = {0x4d, 0x89, 0xf9};
        void *hook = stc_hook(i);
        unsigned char *s = p + stc_stub(i);
        if (i == STC_PT_SITE) {
            memcpy(s, agent, 3);
            s += 3;
        } else if (i >= 10 && i <= 13) {
            memcpy(s, agent9, 3);
            s += 3;
        } else if (i == STC_OC_Q_SITE) {
            memcpy(s, "\x49\x89\xf8\x49\x89\xe9", 6);
            s += 6;
        } /* mov r8,rdi; mov r9,rbp */
        else if (i == STC_OC_FM_SITE) {
            memcpy(s, "\x4d\x89\xe0\x4c\x8d\x4c\x24\x08", 8);
            s += 8;
        } /* mov r8,r12; lea r9,[rsp+8] */
        else if (i >= STC_SP_TR_SITE && i <= STC_SP_GC_SITE) { /* FR25: the gate */
            const void *gate =
                    i == STC_SP_TR_SITE ? (const void *)&st_sp_gate_tr : (const void *)&st_sp_gate_gs;
            memcpy(s, "\x49\xbb", 2);
            memcpy(s + 2, &gate, 8);
            memcpy(s + 10, "\x4d\x89\x23\x49\x89\x63\x08", 7);
            s += 17; /* mov r11,&gate; mov [r11],r12; mov [r11+8],rsp */
        }
        memcpy(s, jump, 6);
        memcpy(s + 6, &hook, 8);
    }
    /* FR25: the solver's entry stub and its trampoline (mov rax,rsp; mov [rax+0x18],rbx; jmp 0x14e4327). */
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *hook = (void *)stc_sp_solver, *resume = X4P(STC_SP_SOLVER_RESUME);
    memcpy(p + STC_SP_ENTRY_STUB, jump, 6);
    memcpy(p + STC_SP_ENTRY_STUB + 6, &hook, 8);
    memcpy(p + STC_SP_TRAMP, "\x48\x8b\xc4\x48\x89\x58\x18", 7);
    memcpy(p + STC_SP_TRAMP + 7, jump, 6);
    memcpy(p + STC_SP_TRAMP + 13, &resume, 8);
}

/* ---- Site state and swaps ---- */

/* The solver's entry jump to our stub. */
static void stc_sp_entry_jump(unsigned char out[5]) {
    const int32_t d =
            (int32_t)((intptr_t)(stc_page + STC_SP_ENTRY_STUB) - (intptr_t)(X4P(STC_SP_SOLVER) + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &d, 4);
}
/* The solver's entry: 0 original, 1 the jump to our stub, -1 anything else (raw bytes). */
static int stc_sp_entry_state(void) {
    unsigned char now[5], ours[5];
    memcpy(now, (const void *)(X4P(STC_SP_SOLVER)), 5);
    if (!memcmp(now, stc_sp_entry_original, 5)) {
        return 0;
    }
    if (stc_page) {
        stc_sp_entry_jump(ours);
        if (!memcmp(now, ours, 5)) {
            return 1;
        }
    }
    return -1;
}
static int32_t stc_rel(unsigned i, const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(stc_sites[i].site) + 5));
}
/* 0 original, 1 ours, -1 anything else. Read raw: read_local would show the view. */
static int stc_site_state(unsigned i) {
    unsigned char now[5];
    int32_t d;
    memcpy(now, (const void *)(X4P(stc_sites[i].site)), 5);
    if (now[0] != 0xe8) {
        return -1;
    }
    memcpy(&d, now + 1, 4);
    if (d == stc_rel(i, X4P(stc_sites[i].target))) {
        return 0;
    }
    if (stc_page && d == stc_rel(i, stc_page + stc_stub(i))) {
        return 1;
    }
    return -1;
}
/* A page within rel32 reach of every site, with a margin. */
static unsigned char *stc_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(STC_BLOCK)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4P(STC_BLOCK));
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int stc_site_cas(unsigned i, const void *expected, const void *value) {
    const int32_t e = stc_rel(i, expected), v = stc_rel(i, value);
    unsigned char eb[4], vb[4];
    memcpy(eb, &e, 4);
    memcpy(vb, &v, 4);
    return view_cas_bytes(stc_sites[i].site + 1, eb, vb, 4);
}

/* ---- Original-byte view ---- */

/* The view for other modules' pins: the original rel32 of every site that is ours. */
static int stc_overlaps(const void *source, size_t bytes) {
    if (!stc_done && !stc_sp_entry_done) {
        return 0;
    }
    const uintptr_t a = (uintptr_t)source, b = a + bytes;
    if (stc_sp_entry_done && (uintptr_t)(X4P(STC_SP_SOLVER)) < b && (uintptr_t)(X4P(STC_SP_SOLVER)) + 5 > a) {
        return 1;
    }
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        const uintptr_t s = (uintptr_t)(X4P(stc_sites[i].site) + 1);
        if ((stc_done >> i) & 1u && s < b && s + 4 > a) {
            return 1;
        }
    }
    return 0;
}
static void stc_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!stc_done && !stc_sp_entry_done) {
        return;
    }
    const uintptr_t a = (uintptr_t)source;
    if (stc_sp_entry_done) {
        const uintptr_t s = (uintptr_t)(X4P(STC_SP_SOLVER));
        for (unsigned k = 0; k < 5; k++) {
            if (s + k >= a && s + k < a + bytes) {
                ((unsigned char *)copy)[s + k - a] = stc_sp_entry_original[k];
            }
        }
    }
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        if (!((stc_done >> i) & 1u)) {
            continue;
        }
        const int32_t d = stc_rel(i, X4P(stc_sites[i].target));
        unsigned char rel[4];
        memcpy(rel, &d, 4);
        const uintptr_t s = (uintptr_t)(X4P(stc_sites[i].site) + 1);
        for (unsigned k = 0; k < 4; k++) {
            if (s + k >= a && s + k < a + bytes) {
                ((unsigned char *)copy)[s + k - a] = rel[k];
            }
        }
    }
}

/* ---- Restore, arm, ownership ---- */

static void st_chain_restore(void) {
    if (stc_sp_entry_done && stc_sp_entry_state() == 1) {
        unsigned char ours[5];
        stc_sp_entry_jump(ours);
        if (view_cas_bytes(STC_SP_SOLVER, ours, stc_sp_entry_original, 5)) {
            stc_sp_entry_done = 0;
        }
    }
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        if ((stc_done >> i) & 1u && stc_site_state(i) == 1 &&
            stc_site_cas(i, stc_page + stc_stub(i), X4P(stc_sites[i].target))) {
            stc_done &= ~(1ull << i);
        }
    }
    if (!stc_done && !stc_sp_entry_done) {
        st_chain_installed = 0;
        st_chain_restored = 1;
        st_chain_stage = "restored";
        st_sp_gate_clear();
    }
}
/* With st_arm, before the entry swap: every site original, the pins, the page, then the swaps. */
static int st_chain_arm(void) {
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        if (stc_site_state(i) != 0) {
            st_chain_stage = "pins";
            return 0;
        }
    }
    if (!hash_ok(X4P(STC_BLOCK), STC_BLOCK_SIZE, STC_BLOCK_SHA) ||
        !hash_ok(X4P(STC_HELPER), STC_HELPER_SIZE, STC_HELPER_SHA) ||
        !hash_ok(X4P(STC_FM), STC_FM_SIZE, STC_FM_SHA) ||
        !hash_ok(X4P(STC_FM_WRAPPER), STC_FM_WRAPPER_SIZE, STC_FM_WRAPPER_SHA) ||
        !hash_ok(X4P(STC_PT), STC_PT_SIZE, STC_PT_SHA) ||
        !hash_ok(X4P(STC_PT_CONVERT), STC_PT_CONVERT_SIZE, STC_PT_CONVERT_SHA) ||
        !hash_ok(X4P(STC_PT_CALLER), STC_PT_CALLER_SIZE, STC_PT_CALLER_SHA) ||
        !hash_ok(X4P(STC_PT_CALLER2), STC_PT_CALLER2_SIZE, STC_PT_CALLER2_SHA) ||
        !hash_ok(X4P(STC_HIER), STC_HIER_SIZE, STC_HIER_SHA) ||
        !hash_ok(X4P(STC_PS), STC_PS_SIZE, STC_PS_SHA) ||
        !hash_ok(X4P(STC_PS_CALLER), STC_PS_CALLER_SIZE, STC_PS_CALLER_SHA)) {
        st_chain_stage = "pins";
        return 0;
    }
    for (unsigned i = 0; i < 5u; i++) {
        if (!hash_ok(X4P(stc_pc_pins[i].rva), stc_pc_pins[i].size, stc_pc_pins[i].sha)) {
            st_chain_stage = "pins";
            return 0;
        }
    }
    for (unsigned i = 0; i < 4u; i++) {
        if (!hash_ok(X4P(stc_oc_pins[i].rva), stc_oc_pins[i].size, stc_oc_pins[i].sha)) {
            st_chain_stage = "pins";
            return 0;
        }
    }
    for (unsigned i = 0; i < 6u; i++) {
        if (!hash_ok(X4P(stc_sp_pins[i].rva), stc_sp_pins[i].size, stc_sp_pins[i].sha)) {
            st_chain_stage = "pins";
            return 0;
        }
    }
    if (stc_sp_entry_state() != 0) {
        st_chain_stage = "pins";
        return 0;
    }
    if (!stc_page) {
        stc_page = stc_alloc_page();
    }
    if (!stc_page) {
        st_chain_stage = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(stc_page, 0x1000, PAGE_READWRITE, &old)) {
        st_chain_stage = "page";
        return 0;
    }
    stc_write_code(stc_page);
    if (!VirtualProtect(stc_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        st_chain_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), stc_page, 0x1000);
    st_chain_installed = 1;
    st_chain_restored = 0;
    stc_done = 0;
    stc_sp_tr_ret[0] = (uintptr_t)(X4P(0xc6fb4du));
    stc_sp_gs_ret[0] = (uintptr_t)(X4P(0xc72e89u));
    stc_sp_gs_ret[1] = (uintptr_t)(X4P(0xc72f8eu));
    st_sp_gate_clear();
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        if (!stc_site_cas(i, X4P(stc_sites[i].target), stc_page + stc_stub(i))) {
            st_chain_restore();
            st_chain_installed = stc_done != 0;
            st_chain_stage = "cas";
            return 0;
        }
        stc_done |= 1ull << i;
    }
    {
        unsigned char ours[5];
        stc_sp_entry_jump(ours);
        if (!view_cas_bytes(STC_SP_SOLVER, stc_sp_entry_original, ours, 5)) {
            st_chain_restore();
            st_chain_installed = stc_done != 0;
            st_chain_stage = "cas";
            return 0;
        }
        stc_sp_entry_done = 1;
    }
    st_chain_stage = "armed";
    return 1;
}
/* Every swapped site and the entry jump still ours, and the stub page unchanged. */
static int st_chain_owned(void) {
    for (unsigned i = 0; i < ST_CHAIN_SITE_COUNT; i++) {
        if ((stc_done >> i) & 1u && stc_site_state(i) != 1) {
            return 0;
        }
    }
    if (stc_sp_entry_done && stc_sp_entry_state() != 1) {
        return 0;
    }
    unsigned char want[STC_CODE_BYTES];
    stc_write_code(want);
    return stc_page && !memcmp(stc_page, want, sizeof(want));
}
