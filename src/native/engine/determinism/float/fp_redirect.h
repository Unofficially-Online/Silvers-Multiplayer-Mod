/* FP redirect: X4 float computations that Windows and Linux X4 round differently, redone in strict code.
 * Each hooked computation runs natively, then ours from the same inputs; 'redirect' keeps ours.
 * Use it in mixed Windows/Linux sessions; 'shadow' with watched ships shows which input differs, in rows.
 * Turn on: native_gate_fp_redirect = 'shadow', 'writer' or 'redirect'; off by default, on in mixed play.
 * Limits: arms before the first admitted frame; a hooked site that no longer leads here stops the gate.
 * History: docs/native/history/fp_redirect.md */

/* How it works.
 * The flight parameter refresh runs unchanged; its getter, M and writer calls go through hooks that capture
 * their inputs, and after it returns our strict code recomputes the outputs and compares them with native's.
 * 'redirect' also writes ours: the writer's +0x0..+0xc and, on Windows, the spline length, handle length,
 * formation angle, arc length, knot weight, velocity and facing factor. 'writer' writes only the writer's.
 * The solver (safe_pos.h) and the drone factors (drone_factors.h) are compared and redirected the same way.
 * One text for both gates: the platform part defines FR_COMP_A/B, FR_W_FROM_BUFFER, FR_M_*, FR_P_* first. */

/* Entry points (the platform parts: fp_redirect_win.h, linux/gate_fp_redirect.h).
 *   fr_arm_ready(mode, ticks), fr_watch(id)   fr_arm and lua_fp_redirect_watch, at the arm (UI thread)
 *   fr_begin, fr_end, the fr_*_hook functions  the refresh's hooks, on the X4 thread running it
 *   fr_v_seen, fr_mulps_seen, fr_writer_run    the first call's and the writer's hooks
 *   fr_len_seen, fr_handle_seen, fr_pg_seen, fr_bl_seen, fr_aff_seen, fr_vel_seen, fr_fac_seen
 *                                              the Windows sites' stubs, every pass of those instructions
 *   fsp_run, fsp_arm_ready, fsp_lua_mode       the solver's entry hook and its arm
 *   fdr_seen (through fdr_hook_calls), fdr_arm_ready, fdr_stub_write   the drone sites
 *   fr_status(out, size), fr_row(i, out, size) lua_fp_redirect_status and _row: the status row, the rows */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua; tools/build_play_overlay.py sets all three
 * to 'redirect' in mixed Windows/Linux play).
 *   native_gate_fp_redirect          'shadow' | 'writer' | 'redirect'; off by default
 *   native_gate_fp_redirect_solver   'shadow' | 'redirect', after fp_redirect
 *   native_gate_fp_redirect_drones   'shadow' | 'redirect', after fp_redirect
 *   native_gate_fp_redirect_watch, _ticks   diagnostic: up to 4 saved IDs, rows in ticks 1..N
 * Stop reason FR_STOP_REASON: a hooked site no longer leads here, or redirect inputs could not be read. */
#include <float.h>
#include "determinism/float/spline_length.h"

/* ---- Strict float build ---- */

#if defined(__FAST_MATH__) || !defined(FLT_EVAL_METHOD) || FLT_EVAL_METHOD != 0
#error "determinism/float/fp_redirect.h needs strict IEEE single precision (no fast-math, FLT_EVAL_METHOD 0)"
#endif
#if defined(__clang__)
#pragma clang fp contract(off)
#endif

/* ---- Stop reason, limits, modes and fields ---- */

#define FR_STOP_REASON 179u
#define FR_IDS 4u
#define FR_RECORDS 32768u /* the load's compared calls and the ticks' watched ones */
#define FR_THREADS 128u
/* redirect: shadow plus ours written; writer: only the writer's +0x0..+0xc written. */
enum {
    FR_OFF = 0,
    FR_SHADOW = 1,
    FR_REDIRECT = 2,
    FR_WRITER = 3
};
enum {
    FR_F0 = 0,
    FR_F4,
    FR_F24,
    FR_M,
    FR_F0_OUT,
    FR_F4_OUT,
    FR_P0,
    FR_P4,
    FR_P8,
    FR_PC,
    FR_W0,
    FR_W4,
    FR_W8,
    FR_WC,
    FR_LEN,
    FR_HANDLE,
    FR_PG,
    FR_BL,
    FR_AFF,
    FR_VEL,
    FR_FAC,
    FR_FIELDS
};
enum {
    FR_SEEN_G4 = 1u,
    FR_SEEN_G0 = 2u,
    FR_SEEN_M4 = 4u,
    FR_SEEN_M0 = 8u,
    FR_SEEN_COMP = 16u
};
typedef void (*fr_refresh_fn)(void *, void *, uint64_t);
typedef float (*fr_getter_fn)(void *, void *, void *);
typedef float (*fr_m_fn)(FR_M_PARAMS);
typedef void (*fr_params_fn)(FR_P_PARAMS);
static fr_refresh_fn fr_native_refresh;
static fr_getter_fn fr_native_g4, fr_native_g0;
static fr_m_fn fr_native_m;
/* The refresh's first call (Linux 0x148cb50, Windows 0x6dc610), on every path. */
static fr_params_fn fr_native_params;
enum {
    FR_HIT_G4 = 0,
    FR_HIT_G0,
    FR_HIT_M4,
    FR_HIT_M0,
    FR_HIT_PARAMS,
    FR_HIT_PARAMS_FLAG,
    FR_HIT_V,
    FR_HIT_MULPS,
    FR_HIT_WRITER,
    FR_HIT_LEN0,
    FR_HIT_LEN1,
    FR_HIT_HANDLE0,
    FR_HIT_HANDLE3 = FR_HIT_HANDLE0 + 3,
    FR_HIT_PG,
    FR_HIT_BL100,
    FR_HIT_BL10,
    FR_HIT_BLN,
    FR_HIT_BL_FOREIGN,
    FR_HIT_AFF,
    FR_HIT_VEL,
    FR_HIT_FAC,
    FR_HITS
};
enum {
    FR_PSEEN_V = 1u,
    FR_PSEEN_MULPS = 2u
};
static uint32_t fr_k_read(void); /* the platform's table float K (below) */
typedef uint64_t (*fr_writer_fn)(void *, void *, void *, void *);
static fr_writer_fn fr_native_writer; /* Linux 0x14811c0, Windows 0x6db200 (o20, D, A, slot) */
enum {
    FR_KIND_COMPARE = 0,
    FR_KIND_PARAMS = 1
};
/* params rows: the slot's +0x0..+0x30 and +0x100..+0x130, before and after the call */
#define FR_WINDOW 0x30u

/* ---- The strict recomputation: one source for both platforms. Constants as their bits. ---- */

static float fr_f32(uint32_t bits) {
    float f;
    memcpy(&f, &bits, 4);
    return f;
}
static uint32_t fr_bits(float f) {
    uint32_t bits;
    memcpy(&bits, &f, 4);
    return bits;
}
static float fr_abs(float f) {
    return fr_f32(fr_bits(f) & 0x7fffffffu);
}
#define FR_ONE 0x3f800000u /* 1.0 (Linux 0x2e24600, Windows 0x142cbe5d4) */
#define FR_LERP_A 0x42c80000u /* 100.0 (Linux 0x2d5f3b4; Windows folds a = 100, a-b = 99) */
#define FR_LERP_EPS 0x3727c5acu /* 1e-5 (Linux 0x2e2716c, Windows 0x142cbe088) */
#define FR_HALF 0x3f000000u /* 0.5 (Linux 0x2def394; Windows folds (a+b)/2 = 50.5) */
#define FR_M_EPS 0x38d1b717u /* 1e-4 (Linux 0x2d1c600, Windows 0x142cbe0ac) */
static float fr_lerp(float x0, float x1, float a, float b, float x, float eps) {
    if (eps > fr_abs(x0 - x1)) {
        float s = b + a;
        return s * fr_f32(FR_HALF);
    }
    if (x0 >= x) {
        return a;
    }
    if (x >= x1) {
        return b;
    }
    float t = x - x0;
    t = t * (b - a);
    t = t / (x1 - x0);
    return t + a;
}
static float fr_m(unsigned flag, float a, float b, float c) {
    float d = b - a;
    if (fr_f32(FR_M_EPS) > fr_abs(d)) {
        return fr_f32(FR_ONE);
    }
    float r = c - a;
    r = r + r;
    r = r / d;
    r = r < 0.0f ? 0.0f : r;
    if (flag & 0xffu) {
        r = fr_f32(FR_ONE) < r ? fr_f32(FR_ONE) : r;
    }
    return r;
}
/* +0x24, +0x4, +0x0 from comp[A], comp[B], G4, G0 and w (bits in, bits out). */
static void fr_recompute(uint32_t ca, uint32_t cb, uint32_t g4, uint32_t g0, uint32_t w, uint32_t out[3]) {
    const float one = fr_f32(FR_ONE), x1 = one / fr_f32(ca), x0 = one / fr_f32(cb), wf = fr_f32(w);
    const float m = x1 < wf ? x1 : wf, x = x0 > m ? x0 : m;
    const float l = fr_lerp(x0, x1, fr_f32(FR_LERP_A), one, x, fr_f32(FR_LERP_EPS));
    out[0] = fr_bits(fr_f32(g0) * l);
    out[1] = g4;
    out[2] = fr_bits(x1);
}
/* The first call's +0x0..+0xc: new = max(K, |v_lane|) / d, kept when larger than the slot's. Windows
 * multiplies by 1/d instead; ours divides, as Linux. */
static uint32_t fr_p_new(uint32_t k, uint32_t lane, uint32_t d, uint32_t cur) {
    const float kf = fr_f32(k), a = fr_abs(fr_f32(lane)), m = kf > a ? kf : a, n = m / fr_f32(d),
                c = fr_f32(cur);
    return fr_bits(n > c ? n : c);
}
static void fr_p_recompute(const uint32_t v[8], uint32_t k, uint32_t d, const uint32_t cur[4],
                           uint32_t out[4]) {
    out[0] = fr_p_new(k, v[2], d, cur[0]);
    out[1] = fr_p_new(k, v[2], d, cur[1]);
    out[2] = fr_p_new(k, v[0], d, cur[2]);
    out[3] = fr_p_new(k, v[1], d, cur[3]);
}
/* The writer's +0x0..+0xc in Linux's order. Windows takes the reciprocal of den once and reassociates q2 and
 * q3: the formula and Windows' order are in the history. */
typedef struct {
    uint32_t a[4], d[5], dm[4], r[5], t_scale, k, t_clamp, p, has_p;
} fr_w_in;
static void fr_w_recompute(const fr_w_in *in, uint32_t out[4]) {
    const float eps = fr_f32(FR_M_EPS), k = fr_f32(in->k);
    float q[4];
    if (eps > fr_abs(fr_f32(in->a[0])) && eps > fr_abs(fr_f32(in->a[1])) && eps > fr_abs(fr_f32(in->a[2])) &&
        eps > fr_abs(fr_f32(in->a[3]))) {
        q[0] = q[1] = q[2] = q[3] = k;
    } else {
        const float d0 = fr_f32(in->d[0]), s = d0 * fr_f32(in->t_scale), r80 = fr_f32(in->r[1]),
                    r88 = fr_f32(in->r[2]);
        float den = d0 * fr_f32(in->r[0]);
        den = den + (s < r80 ? s : r80);
        den = den + (s < r88 ? s : r88);
        for (unsigned i = 0; i < 4; i++) {
            float t = fr_f32(in->a[i]) / den;
            q[i] = t * fr_f32(in->d[1 + i]);
        }
        if (in->has_p) {
            q[2] = q[2] * fr_f32(in->p);
        }
        q[3] = q[3] * fr_f32(in->has_p ? in->p : FR_ONE);
    }
    for (unsigned i = 0; i < 4; i++) {
        q[i] = q[i] * fr_f32(in->dm[i]);
    }
    float x = q[0] * fr_f32(in->t_clamp);
    x = x > k ? x : k;
    q[2] = x < q[2] ? x : q[2];
    q[3] = x < q[3] ? x : q[3];
    for (unsigned i = 0; i < 4; i++) {
        out[i] = fr_bits(q[i]);
    }
}

/* ---- The writer's inputs ---- */

/* Read where the platform lays them out. The five virtuals are getters, called again after native returned:
 * the call changes nothing. 0 when anything cannot be read. */
typedef float (*fr_vfloat_fn)(void *);
static int fr_w_gather(void *o20, const unsigned char *data, const unsigned char *a, const void *table_at,
                       unsigned t_scale, unsigned t_k, unsigned t_clamp, unsigned d0, unsigned dm0,
                       unsigned vt0, fr_w_in *in) {
    const unsigned char *table = NULL, *vt = NULL, *pp = NULL;
    if (!read_local(table_at, &table, 8) || !table || !read_local(a, in->a, 16) ||
        !read_local(data + d0, in->d, 20) || !read_local(data + dm0, in->dm, 16)) {
        return 0;
    }
    if (!read_local(table + t_scale, &in->t_scale, 4) || !read_local(table + t_k, &in->k, 4) ||
        !read_local(table + t_clamp, &in->t_clamp, 4)) {
        return 0;
    }
    if (!read_local((const unsigned char *)o20 + 0x398, &pp, 8)) {
        return 0;
    }
    in->has_p = pp != NULL;
    in->p = FR_ONE;
    if (pp && !read_local(pp + 0x50, &in->p, 4)) {
        return 0;
    }
    if (!read_local(o20, &vt, 8) || !vt) {
        return 0;
    }
    for (unsigned i = 0; i < 5; i++) {
        fr_vfloat_fn fn = NULL;
        if (!read_local(vt + vt0 + 8u * i, &fn, 8) || !fn) {
            return 0;
        }
        in->r[i] = fr_bits(fn(o20));
    }
    return 1;
}
/* The platform's layout (below). */
static int fr_w_read(void *o20, const unsigned char *data, const unsigned char *a, fr_w_in *in);

/* ---- State ---- */

typedef struct {
    unsigned depth, seen;
    unsigned char *slot;
    const unsigned char *comp;
    const unsigned char *o20;
    uint32_t ca, cb, g4, g0, w;
    unsigned char vec[16], buf[32];
    uint32_t m_a[2], m_b[2], m_c[2], m_flag[2], m_native[2], m_ours[2], m_pre[2];
    unsigned char *pslot;
    unsigned pdepth, pseen;
    uint32_t pd, pk, pv[8], pcur[4]; /* the first call's */
    unsigned wn, wsame;
    fr_w_in w_in;
    uint32_t w_native[4], w_ours[4]; /* its last writer call */
} fr_ctx;
/* A compared call kept for rows: the ship's runtime ID, its key resolved at once in admitted ticks, after
 * admission (fr_row) for the load's calls, whose identities are not sealed yet. */
typedef struct {
    volatile LONG64 ready;
    uint64_t tick, key, runtime;
    uint32_t thread, seen, kind, flag;
    unsigned char pre[2 * FR_WINDOW], post[2 * FR_WINDOW];
    uint32_t pseen, pd, pk, pv[8], pcur[4], pours[4];
    uint32_t wn, wsame;
    fr_w_in w_in;
    uint32_t w_native[4], w_ours[4];
    uint32_t ca, cb, g4, g0, w, native[3], ours[3], v8, v12;
    unsigned char vec[16], buf[32];
    uint32_t m_a[2], m_b[2], m_c[2], m_flag[2], m_native[2], m_ours[2], m_pre[2];
} fr_record_t;
static volatile LONG64 fr_thread_keys[FR_THREADS];
static fr_ctx fr_ctxs[FR_THREADS];
static fr_record_t fr_ring[FR_RECORDS];
static uint64_t fr_ids[FR_IDS];
static unsigned fr_id_count, fr_installed, fr_restored;
static int fr_mode;
static uint64_t fr_ticks = 3;
static const char *fr_stage = "idle";
static volatile LONG64 fr_calls, fr_compared, fr_load_compared, fr_skipped, fr_nested, fr_unfinished,
        fr_no_context, fr_orphans;
static volatile LONG64 fr_m_branch, fr_v8_branch, fr_comp_changed, fr_records, fr_dropped, fr_failures,
        fr_w_unread, fr_w_written, fr_len_written, fr_handle_written, fr_pg_written;
static volatile LONG64 fr_bl_written, fr_aff_written; /* the highway splines */
static volatile LONG64 fr_vel_written; /* the velocity */
static volatile LONG64 fr_fac_written; /* the facing factor */
static volatile LONG64 fr_n[FR_FIELDS], fr_diff[FR_FIELDS], fr_max_ulp[FR_FIELDS];
/* Every stub's entries, counted before anything else: a hook that never fires shows as 0 here. */
static volatile LONG64 fr_hits[FR_HITS];
/* The row scan (fr_row, UI thread only): next record, rows given, records scanned and those with a saved
 * key. */
static uint64_t fr_scan, fr_emitted, fr_scanned, fr_keyed, fr_ordinals[FR_IDS], fr_ordinal_tick[FR_IDS];

/* ---- Contexts and counters ---- */

/* This thread's context; claimed on first use (X4's threads are a fixed pool; a full table only skips). */
static fr_ctx *fr_context(int claim) {
    const LONG64 key = (LONG64)GetCurrentThreadId() + 1;
    for (unsigned i = 0; i < FR_THREADS; i++) {
        if (fr_thread_keys[i] == key) {
            return &fr_ctxs[i];
        }
    }
    if (!claim) {
        return NULL;
    }
    for (unsigned i = 0; i < FR_THREADS; i++) {
        if (!fr_thread_keys[i] && InterlockedCompareExchange64(&fr_thread_keys[i], key, 0) == 0) {
            return &fr_ctxs[i];
        }
    }
    return NULL;
}
/* ulp distance of two floats' bits; 0xffffffff when only one is a NaN or the NaNs differ. */
static uint32_t fr_ulp(uint32_t a, uint32_t b) {
    if (a == b) {
        return 0;
    }
    if ((a & 0x7fffffffu) > 0x7f800000u || (b & 0x7fffffffu) > 0x7f800000u) {
        return 0xffffffffu;
    }
    const int64_t x = (a >> 31) ? -(int64_t)(a & 0x7fffffffu) : (int64_t)a,
                  y = (b >> 31) ? -(int64_t)(b & 0x7fffffffu) : (int64_t)b;
    const int64_t d = x > y ? x - y : y - x;
    return d >= 0xffffffffLL ? 0xfffffffeu : (uint32_t)d;
}
static void fr_field(unsigned field, uint32_t ours, uint32_t native) {
    InterlockedIncrement64(&fr_n[field]);
    if (ours == native) {
        return;
    }
    InterlockedIncrement64(&fr_diff[field]);
    const LONG64 d = (LONG64)fr_ulp(ours, native);
    LONG64 now = fr_max_ulp[field];
    while (d > now) {
        const LONG64 seen = InterlockedCompareExchange64(&fr_max_ulp[field], d, now);
        if (seen == now) {
            break;
        }
        now = seen;
    }
}
/* Comparing from the arm on, the load included. */
static int fr_comparing(void) {
    return (fr_mode == FR_SHADOW || fr_mode == FR_REDIRECT || fr_mode == FR_WRITER) && stats.active;
}
static int fr_writes_writer(void) {
    return fr_mode == FR_REDIRECT || fr_mode == FR_WRITER;
}

/* ---- The refresh: begin, record, end ---- */

/* A refresh begins (Linux: its entry; Windows: its G4 call, the first thing on the path with the getters). */
static fr_ctx *fr_begin(void *slot) {
    if (!fr_comparing()) {
        return NULL;
    }
    fr_ctx *c = fr_context(1);
    if (!c) {
        InterlockedIncrement64(&fr_no_context);
        return NULL;
    }
    if (c->depth) {
        /* The previous one never reached its end; restart. */
        InterlockedIncrement64(&fr_unfinished);
    }
    c->depth = 1;
    c->seen = 0;
    c->slot = slot;
    c->comp = NULL;
    c->o20 = NULL;
    return c;
}
/* A row record for the ship o20 (its runtime ID at +8): in admitted ticks 1..N only a watched ship's, keyed
 * at once; in the load (tick 0) every one, keyed after admission by fr_row. NULL when none is kept. */
static fr_record_t *fr_record_take(const unsigned char *o20, uint32_t kind) {
    const uint64_t tick = stats.issued;
    if (!fr_id_count || tick > fr_ticks || !o20) {
        return NULL;
    }
    uint64_t runtime = 0, key = 0;
    if (!read_local(o20 + 8, &runtime, 8) || !runtime) {
        return NULL;
    }
    if (tick) {
        unsigned klass = WORLD_KEY_NONE;
        int watched = 0;
        if (!world_identity_installed || !(key = world_identity_key(runtime, &klass)) ||
            klass != WORLD_KEY_SAVED) {
            return NULL;
        }
        for (unsigned i = 0; i < fr_id_count; i++) {
            if (fr_ids[i] == key) {
                watched = 1;
            }
        }
        if (!watched) {
            return NULL;
        }
    }
    const LONG64 index = InterlockedIncrement64(&fr_records) - 1;
    if (index >= (LONG64)FR_RECORDS) {
        InterlockedIncrement64(&fr_dropped);
        return NULL;
    }
    fr_record_t *r = &fr_ring[index];
    r->tick = tick;
    r->key = key;
    r->runtime = runtime;
    r->thread = GetCurrentThreadId() == ui_thread ? 0 : 1;
    r->kind = kind;
    r->flag = 0;
    r->seen = 0;
    return r;
}
static void fr_record_give(fr_record_t *r) {
    InterlockedExchange64(&r->ready, (LONG64)(r - fr_ring) + 1);
}
/* The refresh has written everything: compare, and keep a row candidate. */
static void fr_end(fr_ctx *c) {
    c->depth = 0;
    if ((c->seen & (FR_SEEN_G4 | FR_SEEN_G0)) != (FR_SEEN_G4 | FR_SEEN_G0)) {
        /* The flag or early path. */
        InterlockedIncrement64(&fr_skipped);
        return;
    }
    uint32_t ours[3], native_out[3], v8, v12;
    fr_recompute(c->ca, c->cb, c->g4, c->g0, c->w, ours);
    memcpy(&native_out[0], c->slot, 4);
    memcpy(&native_out[1], c->slot + 4, 4);
    memcpy(&native_out[2], c->slot + 0x24, 4);
    memcpy(&v8, c->slot + 8, 4);
    memcpy(&v12, c->slot + 0xc, 4);
    {
        uint32_t ca, cb;
        memcpy(&ca, c->comp + FR_COMP_A, 4);
        memcpy(&cb, c->comp + FR_COMP_B, 4);
        if (ca != c->ca || cb != c->cb) {
            InterlockedIncrement64(&fr_comp_changed);
        }
    }
    const uint64_t tick = stats.issued;
    InterlockedIncrement64(&fr_compared);
    if (!tick) {
        InterlockedIncrement64(&fr_load_compared);
    }
    if (c->seen & FR_SEEN_COMP) {
        InterlockedIncrement64(&fr_comp_changed);
    }
    if (v8 != 0x43c80000u || v12 != 0x43c80000u) {
        InterlockedIncrement64(&fr_v8_branch);
    }
    const int m4 = (c->seen & FR_SEEN_M4) != 0, m0 = (c->seen & FR_SEEN_M0) != 0;
    if (m4 || m0) {
        InterlockedIncrement64(&fr_m_branch);
    }
    fr_field(FR_F0, ours[0], m0 ? c->m_pre[1] : native_out[0]);
    fr_field(FR_F4, ours[1], m4 ? c->m_pre[0] : native_out[1]);
    fr_field(FR_F24, ours[2], native_out[2]);
    fr_field(FR_F0_OUT, m0 ? fr_bits(fr_f32(c->m_ours[1]) * fr_f32(ours[0])) : ours[0], native_out[0]);
    fr_field(FR_F4_OUT, m4 ? fr_bits(fr_f32(c->m_ours[0]) * fr_f32(ours[1])) : ours[1], native_out[1]);
    fr_record_t *r = fr_record_take(c->o20, FR_KIND_COMPARE);
    if (!r) {
        return;
    }
    r->seen = c->seen;
    r->ca = c->ca;
    r->cb = c->cb;
    r->g4 = c->g4;
    r->g0 = c->g0;
    r->w = c->w;
    memcpy(r->vec, c->vec, 16);
    memcpy(r->buf, c->buf, 32);
    memcpy(r->native, native_out, 12);
    memcpy(r->ours, ours, 12);
    r->v8 = v8;
    r->v12 = v12;
    memcpy(r->m_a, c->m_a, 8);
    memcpy(r->m_b, c->m_b, 8);
    memcpy(r->m_c, c->m_c, 8);
    memcpy(r->m_flag, c->m_flag, 8);
    memcpy(r->m_native, c->m_native, 8);
    memcpy(r->m_ours, c->m_ours, 8);
    memcpy(r->m_pre, c->m_pre, 8);
    fr_record_give(r);
}

/* ---- Hooks (shared; the platform part routes the sites here and sets fr_native_*) ---- */

/* which 0: G4 (first, +0x4), 1: G0 (+0x0). Called with what the native getter returned. */
static void fr_getter_seen(unsigned which, void *comp, void *o20, const unsigned char *buf, float value) {
    fr_ctx *c = fr_context(0);
    if (!c || !c->depth) {
        /* A refresh not entered through our hook. */
        if (fr_comparing()) {
            InterlockedIncrement64(&fr_orphans);
        }
        return;
    }
    if (c->comp && c->comp != comp) {
        c->seen |= FR_SEEN_COMP;
    }
    c->comp = comp;
    c->o20 = o20;
    if (which == 0) {
        c->g4 = fr_bits(value);
        c->seen |= FR_SEEN_G4;
        memcpy(c->vec, buf + FR_W_FROM_BUFFER - 8, 16);
        memcpy(&c->w, buf + FR_W_FROM_BUFFER, 4);
        memcpy(c->buf, buf, 32);
    } else {
        c->g0 = fr_bits(value);
        c->seen |= FR_SEEN_G0;
        memcpy(&c->ca, c->comp + FR_COMP_A, 4);
        memcpy(&c->cb, c->comp + FR_COMP_B, 4);
    }
}
/* which 0: the M for +0x4 (first), 1: for +0x0. Reads the slot value native is about to multiply. */
static void fr_m_seen(unsigned which, uint64_t flag, float a, float b, float c_lane, float native) {
    fr_ctx *c = fr_context(0);
    if (!c || !c->depth) {
        /* A refresh not entered through our hook. */
        if (fr_comparing()) {
            InterlockedIncrement64(&fr_orphans);
        }
        return;
    }
    c->seen |= which ? FR_SEEN_M0 : FR_SEEN_M4;
    c->m_a[which] = fr_bits(a);
    c->m_b[which] = fr_bits(b);
    c->m_c[which] = fr_bits(c_lane);
    c->m_flag[which] = (uint32_t)(flag & 0xffu);
    c->m_native[which] = fr_bits(native);
    c->m_ours[which] = fr_bits(fr_m((unsigned)(flag & 0xffu), a, b, c_lane));
    memcpy(&c->m_pre[which], c->slot + (which ? 0 : 4), 4);
    fr_field(FR_M, c->m_ours[which], c->m_native[which]);
}
static float fr_g4_hook(void *comp, void *o20, void *buf) {
    InterlockedIncrement64(&fr_hits[FR_HIT_G4]);
    const float v = fr_native_g4(comp, o20, buf);
    fr_getter_seen(0, comp, o20, buf, v);
    return v;
}
static float fr_g0_hook(void *comp, void *o20, void *buf) {
    InterlockedIncrement64(&fr_hits[FR_HIT_G0]);
    const float v = fr_native_g0(comp, o20, buf);
    fr_getter_seen(1, comp, o20, buf, v);
    return v;
}
static float fr_m4_hook(FR_M_PARAMS) {
    InterlockedIncrement64(&fr_hits[FR_HIT_M4]);
    const float v = fr_native_m(FR_M_ARGS);
    fr_m_seen(0, flag, a, b, c, v);
    return v;
}
static float fr_m0_hook(FR_M_PARAMS) {
    InterlockedIncrement64(&fr_hits[FR_HIT_M0]);
    const float v = fr_native_m(FR_M_ARGS);
    fr_m_seen(1, flag, a, b, c, v);
    return v;
}
/* The refresh's first call, on every path: counted by flag, and for watched ships the slot's two windows
 * before and after it. */
static void fr_params_hook(FR_P_PARAMS) {
    InterlockedIncrement64(&fr_hits[FR_HIT_PARAMS]);
    if (flag & 0xffu) {
        InterlockedIncrement64(&fr_hits[FR_HIT_PARAMS_FLAG]);
    }
    fr_ctx *c = fr_comparing() && slot ? fr_context(1) : NULL;
    if (c) {
        c->pslot = slot;
        c->pdepth = 1;
        c->pseen = 0;
        c->wn = 0;
        c->wsame = 0;
    }
    fr_record_t *r = c ? fr_record_take((const unsigned char *)o20, FR_KIND_PARAMS) : NULL;
    if (r) {
        r->flag = (uint32_t)(flag & 0xffu);
        memcpy(r->pre, slot, FR_WINDOW);
        memcpy(r->pre + FR_WINDOW, slot + 0x100, FR_WINDOW);
    }
    fr_native_params(FR_P_ARGS);
    if (!c) {
        return;
    }
    c->pdepth = 0;
    uint32_t ours[4] = {0, 0, 0, 0};
    if (c->pseen & FR_PSEEN_V) {
        uint32_t native[4];
        fr_p_recompute(c->pv, c->pk, c->pd, c->pcur, ours);
        memcpy(native, slot, 16);
        for (unsigned i = 0; i < 4; i++) {
            fr_field(FR_P0 + i, ours[i], native[i]);
        }
    }
    if (r) {
        r->pseen = c->pseen;
        r->pd = c->pd;
        r->pk = c->pk;
        memcpy(r->pv, c->pv, 32);
        memcpy(r->pcur, c->pcur, 16);
        memcpy(r->pours, ours, 16);
        r->wn = c->wn;
        r->wsame = c->wsame;
        r->w_in = c->w_in;
        memcpy(r->w_native, c->w_native, 16);
        memcpy(r->w_ours, c->w_ours, 16);
        memcpy(r->post, slot, FR_WINDOW);
        memcpy(r->post + FR_WINDOW, slot + 0x100, FR_WINDOW);
        fr_record_give(r);
    }
}
/* After v is filled, right before the max block: v (32 bytes at buf), d, K and the slot's +0x0..+0xc as they
 * are. */
static void fr_v_seen(const unsigned char *buf, float d) {
    InterlockedIncrement64(&fr_hits[FR_HIT_V]);
    fr_ctx *c = fr_context(0);
    if (!c || !c->pdepth) {
        if (fr_comparing()) {
            InterlockedIncrement64(&fr_orphans);
        }
        return;
    }
    c->pseen |= FR_PSEEN_V;
    c->pd = fr_bits(d);
    c->pk = fr_k_read();
    memcpy(c->pv, buf, 32);
    memcpy(c->pcur, c->pslot, 16);
}
/* The branch through Linux 0x14811c0 / Windows 0x6db200 began. */
static void fr_mulps_seen(void) {
    InterlockedIncrement64(&fr_hits[FR_HIT_MULPS]);
    fr_ctx *c = fr_context(0);
    if (c && c->pdepth) {
        c->pseen |= FR_PSEEN_MULPS;
    }
}
/* Either call of the writer: native first, then ours compared with what the slot holds. 'redirect' writes
 * ours before the caller reads it; inputs that cannot be read there are a failure, so the session stops. */
static uint64_t fr_writer_run(void *o20, void *data, void *a, void *slot) {
    InterlockedIncrement64(&fr_hits[FR_HIT_WRITER]);
    const uint64_t result = fr_native_writer(o20, data, a, slot);
    if (!fr_comparing() || !o20 || !data || !a || !slot) {
        return result;
    }
    fr_w_in in;
    uint32_t ours[4], native[4];
    if (!fr_w_read(o20, (const unsigned char *)data, (const unsigned char *)a, &in)) {
        InterlockedIncrement64(&fr_w_unread);
        if (fr_writes_writer()) {
            InterlockedIncrement64(&fr_failures);
        }
        return result;
    }
    fr_w_recompute(&in, ours);
    memcpy(native, slot, 16);
    for (unsigned i = 0; i < 4; i++) {
        fr_field(FR_W0 + i, ours[i], native[i]);
    }
    if (fr_writes_writer() && memcmp(ours, native, 16)) {
        memcpy(slot, ours, 16);
        InterlockedIncrement64(&fr_w_written);
    }
    fr_ctx *c = fr_context(0);
    if (c && c->pdepth) {
        ++c->wn;
        c->wsame = (unsigned char *)slot == c->pslot;
        c->w_in = in;
        memcpy(c->w_native, native, 16);
        memcpy(c->w_ours, ours, 16);
    }
    return result;
}

/* ---- Splines (Windows sites; determinism/float/spline_length.h) ---- */

/* The segment length where Windows inlines BezierSpline::Set. This owns the store; it returns what
 * the block's register holds afterwards: native, or ours in 'redirect'. */
static inline uint32_t fr_len_seen(unsigned which, unsigned char *element, uint32_t native) {
    InterlockedIncrement64(&fr_hits[FR_HIT_LEN0 + which]);
    uint32_t value = native, stored = sl_stored_windows(native);
    if (fr_comparing()) {
        const uint32_t ours = sl_length(element + 0x60);
        fr_field(FR_LEN, ours, native);
        if (fr_mode == FR_REDIRECT) {
            value = ours;
            if (sl_stored_linux(ours) != stored) {
                InterlockedIncrement64(&fr_len_written);
            }
            stored = sl_stored_linux(ours);
        }
    }
    memcpy(element + 0x18, &stored, 4);
    return value;
}
/* The Bezier handle length d / 3 where the caller left it 0; returns the register's value
 * afterwards. */
static inline uint32_t fr_handle_seen(unsigned which, uint32_t d, uint32_t k) {
    InterlockedIncrement64(&fr_hits[FR_HIT_HANDLE0 + (which & 3u)]);
    const uint32_t native = sl_handle_windows(d, k);
    if (!fr_comparing()) {
        return native;
    }
    const uint32_t ours = sl_handle(d);
    fr_field(FR_HANDLE, ours, native);
    if (fr_mode != FR_REDIRECT) {
        return native;
    }
    if (ours != native) {
        InterlockedIncrement64(&fr_handle_written);
    }
    return ours;
}
/* A PointGuard formation slot's angle as Linux forms it: rem / ((m+1) + (m+1)), times 2 pi. */
static inline uint32_t fr_pg_angle(uint32_t rem_bits, uint32_t m1_bits) {
    float rem, m1, t, a;
    memcpy(&rem, &rem_bits, 4);
    memcpy(&m1, &m1_bits, 4);
    t = rem / (m1 + m1);
    a = t * 6.28318548f;
    uint32_t bits;
    memcpy(&bits, &a, 4);
    return bits;
}
/* Windows' rem * (pi / (m+1)): another rounding. */
static inline uint32_t fr_pg_angle_windows(uint32_t rem_bits, uint32_t m1_bits) {
    float rem, m1, k, a;
    memcpy(&rem, &rem_bits, 4);
    memcpy(&m1, &m1_bits, 4);
    k = 3.14159274f / m1;
    a = rem * k;
    uint32_t bits;
    memcpy(&bits, &a, 4);
    return bits;
}
/* The angle the step goes on with: native, or ours in 'redirect'. */
static inline uint32_t fr_pg_seen(unsigned which, uint32_t rem, uint32_t m1) {
    (void)which;
    InterlockedIncrement64(&fr_hits[FR_HIT_PG]);
    const uint32_t native = fr_pg_angle_windows(rem, m1);
    if (!fr_comparing()) {
        return native;
    }
    const uint32_t ours = fr_pg_angle(rem, m1);
    fr_field(FR_PG, ours, native);
    if (fr_mode != FR_REDIRECT) {
        return native;
    }
    if (ours != native) {
        InterlockedIncrement64(&fr_pg_written);
    }
    return ours;
}
/* After ComputeLength(n) stored native's arc length at the segment's +8: ours compared, and stored in
 * 'redirect'. */
static inline void fr_bl_seen(unsigned char *segment, uint32_t n) {
    InterlockedIncrement64(&fr_hits[n == 100u ? FR_HIT_BL100 : n == 10u ? FR_HIT_BL10 : FR_HIT_BLN]);
    if (!fr_comparing()) {
        return;
    }
    uint32_t native;
    memcpy(&native, segment + 8, 4);
    const uint32_t ours = sl_arc_length(segment + X4_OFF_BEZIER_SPLINE_COEFFICIENTS, n);
    fr_field(FR_BL, ours, native);
    if (fr_mode == FR_REDIRECT && ours != native) {
        memcpy(segment + 8, &ours, 4);
        InterlockedIncrement64(&fr_bl_written);
    }
}
/* AffineSpline's knot weight from sum and dp: native (2/sum)*dp, or ours dp/(sum*0.5) in 'redirect'. */
static inline uint32_t fr_aff_seen(unsigned which, uint32_t sum, uint32_t dp) {
    (void)which;
    InterlockedIncrement64(&fr_hits[FR_HIT_AFF]);
    const uint32_t native = sl_affine_weight_windows(sum, dp);
    if (!fr_comparing()) {
        return native;
    }
    const uint32_t ours = sl_affine_weight(sum, dp);
    fr_field(FR_AFF, ours, native);
    if (fr_mode != FR_REDIRECT) {
        return native;
    }
    if (ours != native) {
        InterlockedIncrement64(&fr_aff_written);
    }
    return ours;
}

/* ---- Flight: the Linear model's step ---- */

/* The velocity store v = (r0*0 + 0*r1) + (s,s,s,0)*r2, Linux's whole product. Windows keeps only the
 * last term, which stores -0 for a ship at rest where Linux stores +0. */
static inline void fr_velocity(const uint32_t rows[12], uint32_t s, uint32_t out[4]) {
    const float z = 0.0f, sf = fr_f32(s);
    for (unsigned k = 0; k < 4; k++) {
        const float a = fr_f32(rows[k]) * z, b = z * fr_f32(rows[4 + k]),
                    c = (k < 3u ? sf : z) * fr_f32(rows[8 + k]);
        out[k] = fr_bits((a + b) + c);
    }
}
/* Windows' last term only. */
static inline void fr_velocity_windows(const uint32_t rows[12], uint32_t s, uint32_t out[4]) {
    const float z = 0.0f, sf = fr_f32(s);
    for (unsigned k = 0; k < 4; k++) {
        out[k] = fr_bits((k < 3u ? sf : z) * fr_f32(rows[8 + k]));
    }
}
/* Returns lane 0 of native's product, so every register leaves as native left it; 'redirect' stores ours at
 * bank+0x40. */
static inline uint32_t fr_vel_seen(unsigned which, unsigned char *bank, uint32_t s) {
    (void)which;
    InterlockedIncrement64(&fr_hits[FR_HIT_VEL]);
    uint32_t native[4];
    memcpy(native, bank + 0x40, 16);
    if (!fr_comparing()) {
        return native[0];
    }
    uint32_t rows[12], ours[4];
    memcpy(rows, bank + 0x10, 48);
    fr_velocity(rows, s, ours);
    unsigned k = 0;
    while (k < 3u && ours[k] == native[k]) {
        ++k;
    }
    fr_field(FR_VEL, ours[k], native[k]);
    if (fr_mode == FR_REDIRECT && memcmp(ours, native, 16)) {
        memcpy(bank + 0x40, ours, 16);
        InterlockedIncrement64(&fr_vel_written);
    }
    return native[0];
}
/* The facing factor 1 - m/(pi/2), as Linux divides. */
static inline uint32_t fr_facing(uint32_t m) {
    const float a = fr_f32(m);
    return fr_bits(1.0f - a / 1.57079637f);
}
/* Windows multiplies by the rounded 2/pi. */
static inline uint32_t fr_facing_windows(uint32_t m) {
    const float a = fr_f32(m);
    return fr_bits(1.0f - a * 0.636619747f);
}
/* The factor the step goes on with: native, or ours in 'redirect'. */
static inline uint32_t fr_fac_seen(unsigned which, uint32_t m, uint32_t native) {
    (void)which;
    InterlockedIncrement64(&fr_hits[FR_HIT_FAC]);
    if (!fr_comparing()) {
        return native;
    }
    const uint32_t ours = fr_facing(m);
    fr_field(FR_FAC, ours, native);
    if (fr_mode != FR_REDIRECT) {
        return native;
    }
    if (ours != native) {
        InterlockedIncrement64(&fr_fac_written);
    }
    return ours;
}

/* ---- Configuration ---- */

/* A saved ID to row; before arming. A loading-UI rerun: an ID already watched is accepted, a new one
 * refused. */
static int fr_watch(uint64_t id) {
    if (!id) {
        return 0;
    }
    for (unsigned i = 0; i < fr_id_count; i++) {
        if (fr_ids[i] == id) {
            return 1;
        }
    }
    if (fr_installed || fr_id_count >= FR_IDS) {
        return 0;
    }
    fr_ids[fr_id_count++] = id;
    return 1;
}
/* Checks shared by both arms; the platform installs afterwards. */
static int fr_arm_ready(int mode, uint64_t ticks) {
    if (mode != FR_SHADOW && mode != FR_REDIRECT && mode != FR_WRITER) {
        fr_stage = "mode";
        return 0;
    }
    if (!ticks || ticks > 600) {
        fr_stage = "ticks";
        return 0;
    }
    if (!stats.active || (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread) {
        fr_stage = "refused";
        return 0;
    }
    if (fr_id_count && !world_identity_installed) {
        fr_stage = "needs";
        return 0;
    }
    fr_ticks = ticks;
    fr_calls = fr_compared = fr_load_compared = fr_skipped = fr_nested = fr_unfinished = fr_no_context =
            fr_orphans = 0;
    fr_m_branch = fr_v8_branch = fr_comp_changed = fr_records = fr_dropped = fr_failures = fr_w_unread =
            fr_w_written = fr_len_written = fr_handle_written = fr_pg_written = 0;
    fr_bl_written = fr_aff_written = fr_vel_written = fr_fac_written = 0;
    fr_scan = fr_emitted = fr_scanned = fr_keyed = 0;
    memset(fr_ordinal_tick, 0xff, sizeof(fr_ordinal_tick));
    for (unsigned f = 0; f < FR_FIELDS; f++) {
        fr_n[f] = fr_diff[f] = fr_max_ulp[f] = 0;
    }
    for (unsigned h = 0; h < FR_HITS; h++) {
        fr_hits[h] = 0;
    }
    return 1;
}

/* ---- The GetSafePos solver (determinism/float/safe_pos.h); the platform installs the entry ---- */

#include "determinism/float/safe_pos.h"
enum {
    FSP_OFF = 0,
    FSP_SHADOW = 1,
    FSP_REDIRECT = 2
};
/* fsp_route: through the step chain's entry hook, which owns the entry. */
static int fsp_mode, fsp_installed, fsp_route;
static const char *fsp_stage = "idle";
static volatile LONG64 fsp_calls, fsp_ours, fsp_n, fsp_diff, fsp_max_ulp, fsp_order, fsp_move, fsp_invalid,
        fsp_x0, fsp_nocopy;
/* The native solver with the platform's other arguments. */
typedef void (*fsp_native_fn)(const void *args, void *vec, float *p);
/* The box order after both solvers, the bytes each box means (+0x24..+0x2f are padding the Linux swap
 * leaves). */
static int fsp_same_order(const unsigned char *a, const unsigned char *b, size_t n) {
    for (size_t i = 0; i < n; i++, a += FSP_BOX, b += FSP_BOX) {
        if (memcmp(a, b, 0x24) || memcmp(a + 0x30, b + 0x30, FSP_BOX - 0x30)) {
            return 0;
        }
    }
    return 1;
}
static void fsp_run(fsp_native_fn native, const void *args, void *vec, float *p, float r, const float *dir,
                    float a5, int allow_y, const float *move, float a9, int x0) {
    InterlockedIncrement64(&fsp_calls);
    const int mode = fsp_mode;
    if (mode == FSP_OFF || !stats.active) {
        native(args, vec, p);
        return;
    }
    if (move) {
        InterlockedIncrement64(&fsp_move);
        native(args, vec, p);
        return;
    }
    uintptr_t b = 0, e = 0;
    float probe[4];
    if (!vec || !p || !dir || !read_local(vec, &b, 8) || !read_local((const unsigned char *)vec + 8, &e, 8) ||
        e < b || (e - b) % FSP_BOX || (e - b) / FSP_BOX > FSP_MAX_BOXES || !read_local(p, probe, 16) ||
        !read_local(dir, probe, 16)) {
        InterlockedIncrement64(&fsp_invalid);
        native(args, vec, p);
        return;
    }
    unsigned char *begin = (unsigned char *)b;
    const size_t n = (e - b) / FSP_BOX, bytes = n * FSP_BOX;
    if (x0) {
        InterlockedIncrement64(&fsp_x0);
    }
    unsigned char *raw = (unsigned char *)malloc(bytes + 32),
                  *copy = raw ? (unsigned char *)(((uintptr_t)raw + 15) & ~(uintptr_t)15) : NULL;
    if (copy && bytes && !read_local(begin, copy, bytes)) {
        free(raw);
        InterlockedIncrement64(&fsp_invalid);
        native(args, vec, p);
        return;
    }
    if (!copy) { /* no compare: the mode's own solver on the game's memory */
        InterlockedIncrement64(&fsp_nocopy);
        if (mode == FSP_REDIRECT) {
            fsp_solve(begin, n, p, r, dir, a5, allow_y, NULL, a9);
            InterlockedIncrement64(&fsp_ours);
        } else {
            native(args, vec, p);
        }
        return;
    }
    _Alignas(16) float other[4];
    memcpy(other, p, 16);
    uintptr_t cv[3] = {(uintptr_t)copy, (uintptr_t)(copy + bytes), (uintptr_t)(copy + bytes)};
    if (mode == FSP_REDIRECT) {
        native(args, cv, other);
        fsp_solve(begin, n, p, r, dir, a5, allow_y, NULL, a9);
        InterlockedIncrement64(&fsp_ours);
    } else {
        fsp_solve(copy, n, other, r, dir, a5, allow_y, NULL, a9);
        native(args, vec, p);
    }
    uint32_t x[4], y[4];
    memcpy(x, p, 16);
    memcpy(y, other, 16);
    InterlockedIncrement64(&fsp_n);
    if (memcmp(x, y, 16)) {
        InterlockedIncrement64(&fsp_diff);
        LONG64 d = 0;
        for (int k = 0; k < 3; k++) {
            const LONG64 u = (LONG64)fr_ulp(x[k], y[k]);
            if (u > d) {
                d = u;
            }
        }
        LONG64 now = fsp_max_ulp;
        while (d > now) {
            const LONG64 seen = InterlockedCompareExchange64(&fsp_max_ulp, d, now);
            if (seen == now) {
                break;
            }
            now = seen;
        }
    }
    if (!fsp_same_order(begin, copy, n)) {
        InterlockedIncrement64(&fsp_order);
    }
    free(raw);
}
/* Shared arm checks: fp_redirect armed, before the first admitted frame on the UI thread, the portable math's
 * known answers and the solver's own (fsp_selftest: determinism/float/safe_pos.h compiled as written). */
static int fsp_arm_ready(int mode) {
    if (mode != FSP_SHADOW && mode != FSP_REDIRECT) {
        fsp_stage = "mode";
        return 0;
    }
    if (!fr_installed || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        fsp_stage = "refused";
        return 0;
    }
    if (x4pm_kat() != X4PM_KAT_EXPECTED || !fsp_selftest()) {
        fsp_stage = "kat";
        return 0;
    }
    fsp_calls = fsp_ours = fsp_n = fsp_diff = fsp_max_ulp = fsp_order = fsp_move = fsp_invalid = fsp_x0 =
            fsp_nocopy = 0;
    return 1;
}
static int fsp_lua_mode(const char *text, size_t length) {
    if (text && length == 6 && !memcmp(text, "shadow", 6)) {
        return FSP_SHADOW;
    }
    return text && length == 8 && !memcmp(text, "redirect", 8) ? FSP_REDIRECT : -1;
}

/* ---- The drone factors (determinism/float/drone_factors.h) at four sites ---- */

/* Each site's first five bytes become a jmp to its stub on the fp redirect page. The stub calls the
 * platform's common entry, which saves every register in fdr_frame, runs the native op on them, calls
 * fdr_seen and loads them back, the result register as fdr_seen left it. Then the stub runs the tail and
 * jumps back. So exactly one register changes, and the flags it changes are dead at every site.
 * The stub (fdr_stub_write):
 *   +0x00  lea rsp,[rsp-0x80]; push site; call [+0x58]      +0x0d  lea rsp,[rsp+0x88]; the tail; jmp [+0x60]
 *   +0x24  the native op (RIP operands on the copies at +0x4c/+0x50); movss [r11+0x74],out; ret */
#include "determinism/float/drone_factors.h"
enum {
    FDR_OFF = 0,
    FDR_SHADOW = 1,
    FDR_REDIRECT = 2
};
#define FDR_STUB_SIZE 0x70u
#define FDR_RET 0x0du /* the common entry's return address in the stub */
#define FDR_MINI 0x24u /* the native op: the return address + 0x17 */
#define FDR_IN_STACK 0xffu
typedef struct {
    uint32_t site, back; /* Windows RVA / Linux VA; back = the address after the site's bytes */
    /* in_xmm FDR_IN_STACK: the input is the float at the function's rsp + in_stack. */
    uint8_t kind, in_xmm, out_xmm;
    uint8_t in_stack, op_len; /* op_len: the native op's bytes, the rest of site..back is the tail */
    int8_t second; /* a second register the native op writes (-1 none) */
    uint8_t rip[2]; /* offsets of the native op's RIP disp32s (0: none) */
    uint32_t konst[2], konst_at[2]; /* the values they read and where the image holds them (pinned) */
    const char *orig; /* the site's bytes, site..back */
    const char *name;
} fdr_site;
#if defined(_WIN32)
// clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
/* Windows 0x4f1eb0 (registers as the instruction stream holds them there): the spread s in xmm1 (0x4f20e8..0x4f20fc),
 * the time loss p in xmm6 (0x4f248e) with 100 - p in xmm0, the rolled x in xmm0 (0x4f251b) with 100 - x in xmm1, p16
 * in xmm1 (movaps xmm1,xmm14 at 0x4f2774) with 250 in xmm2. */
static const fdr_site fdr_sites[FDR_SITES]={
    {0x4f2100u,0x4f2108u,FDR_SPREAD,1,1,0,8,-1,{4,0},{0x3ea2f983u,0},{X4_RVA_RDATA_FLOAT_INV_PI,0},"\xf3\x0f\x59\x0d\x8c\xc2\x7c\x02","spread"},
    {0x4f24c1u,0x4f24c6u,FDR_TIME,6,0,0,5,-1,{0,0},{0,0},{0,0},"\xf3\x41\x0f\x59\xc0","time"},
    {0x4f252bu,0x4f2530u,FDR_ROLL,0,1,0,5,-1,{0,0},{0,0},{0,0},"\xf3\x41\x0f\x59\xc8","roll"},
    {0x4f2778u,0x4f2784u,FDR_MISS,1,1,0,12,-1,{8,0},{0x39d1b718u,0},{0x2cbe0b8u,0},"\xf3\x0f\x5c\xca\xf3\x0f\x59\x0d\x34\xb9\x7c\x02","miss"},
};
// clang-format on
#else
/* Linux 0x1ded490: s in xmm7 (0x1dedf95), the time loss in xmm1 with 100 - p in xmm0 and 100 in xmm6 (0x1dee21d), x in
 * xmm1 (0x1dedaf4) likewise, p16 at [rsp+0x4c] (stored at 0x1ded501) with p16 - 250 in xmm7 and 0 in xmm1 (0x1dee2bd,
 * 0x1dee2ab). The time and roll sites' jmp reaches into mulss xmm0,[rsp+0x48]: their tail. */
static const fdr_site fdr_sites[FDR_SITES] = {
        {0x1dedf9au,
         0x1dedfa2u,
         FDR_SPREAD,
         7,
         7,
         0,
         8,
         -1,
         {4, 0},
         {0x40490fdbu, 0},
         {0x2e27154u, 0},
         "\xf3\x0f\x5e\x3d\xb2\x91\x03\x01",
         "spread"},
        {0x1dee22au,
         0x1dee234u,
         FDR_TIME,
         1,
         0,
         0,
         4,
         -1,
         {0, 0},
         {0, 0},
         {0, 0},
         "\xf3\x0f\x5e\xc6\xf3\x0f\x59\x44\x24\x48",
         "time"},
        {0x1dedb03u,
         0x1dedb0du,
         FDR_ROLL,
         1,
         0,
         0,
         4,
         -1,
         {0, 0},
         {0, 0},
         {0, 0},
         "\xf3\x0f\x5e\xc6\xf3\x0f\x59\x44\x24\x48",
         "roll"},
        {0x1dee2c1u,
         0x1dee2d9u,
         FDR_MISS,
         FDR_IN_STACK,
         1,
         0x4c,
         24,
         2,
         {4, 16},
         {0x3e99999au, 0x443b8000u},
         {0x2d286fcu, 0x2c793c0u},
         "\xf3\x0f\x10\x15\x33\xa4\xf3\x00\xf3\x0f\x59\xd7\xf3\x0f\x5e\x15\xeb\xb0\xe8\x00\xf3\x0f\x58\xca",
         "miss"},
};
#endif
/* The common entry's frame: the shadow space, the general registers, the function's rsp, the site, the native
 * result, xmm0-15. */
typedef struct {
    uint64_t shadow[4], gpr[9], rsp;
    uint32_t site, native;
    uint64_t pad;
    unsigned char xmm[16][16];
} fdr_frame;
_Static_assert(offsetof(fdr_frame, rsp) == 0x68 && offsetof(fdr_frame, site) == 0x70 &&
                       offsetof(fdr_frame, native) == 0x74 && offsetof(fdr_frame, xmm) == 0x80 &&
                       sizeof(fdr_frame) == 0x180,
               "fdr_frame is the common entry's layout");
static int fdr_mode, fdr_installed;
static const char *fdr_stage = "idle";
static volatile LONG64 fdr_n[FDR_SITES], fdr_diff[FDR_SITES], fdr_ours, fdr_max_ulp, fdr_off;
/* The site's input as it was when the stub was entered. */
static float fdr_input(const fdr_site *s, const fdr_frame *f) {
    float x;
    if (s->in_xmm == FDR_IN_STACK) {
        memcpy(&x, (const unsigned char *)(uintptr_t)f->rsp + s->in_stack, 4);
    } else {
        memcpy(&x, f->xmm[s->in_xmm], 4);
    }
    return x;
}
/* The common entry's call: native in f->native, ours from the input; the result register's lane 0 gets the
 * mode's. */
static void fdr_seen(uint64_t site, fdr_frame *f) {
    const fdr_site *s = &fdr_sites[site % FDR_SITES];
    const float r = fdr_value(s->kind, fdr_input(s, f));
    uint32_t ours;
    memcpy(&ours, &r, 4);
    const uint32_t native = f->native;
    uint32_t out = native;
    InterlockedIncrement64(&fdr_n[site % FDR_SITES]);
    if (ours != native) {
        InterlockedIncrement64(&fdr_diff[site % FDR_SITES]);
        const LONG64 d = (LONG64)fr_ulp(ours, native);
        LONG64 now = fdr_max_ulp;
        while (d > now) {
            const LONG64 seen = InterlockedCompareExchange64(&fdr_max_ulp, d, now);
            if (seen == now) {
                break;
            }
            now = seen;
        }
    }
    if (fdr_mode == FDR_REDIRECT && stats.active) {
        out = ours;
        InterlockedIncrement64(&fdr_ours);
    } else if (fdr_mode == FDR_REDIRECT) {
        InterlockedIncrement64(&fdr_off);
    }
    memcpy(f->xmm[s->out_xmm], &out, 4);
}
/* [REX] 0F op modrm for xmm reg and [r11+disp]: movss (F3, 0x11) to disp8, movups (0x11) to disp32. */
static unsigned fdr_r11_store(unsigned char *p, int scalar, unsigned reg, uint32_t disp) {
    unsigned n = 0;
    if (scalar) {
        p[n++] = 0xf3;
    }
    p[n++] = (unsigned char)(0x41 | (reg >= 8 ? 4 : 0));
    p[n++] = 0x0f;
    p[n++] = 0x11;
    if (disp < 0x80) {
        p[n++] = (unsigned char)(0x43 | (reg & 7) << 3);
        p[n++] = (unsigned char)disp;
    } else {
        p[n++] = (unsigned char)(0x83 | (reg & 7) << 3);
        memcpy(p + n, &disp, 4);
        n += 4;
    }
    return n;
}
/* A site's original bytes as the running build has them (x4/builds.h X4EXPECT: its RIP-relative operand
 * moved). */
#define FDR_ORIG(s) ((const unsigned char *)X4EXPECT((s)->site, (s)->orig, (s)->back - (s)->site))
/* Site i's stub (FDR_STUB_SIZE bytes; position independent but for the two pointers). */
static void fdr_stub_write(unsigned char *p, unsigned i, const void *common, const void *back) {
    const fdr_site *s = &fdr_sites[i];
    const unsigned len = s->back - s->site, tail = len - s->op_len;
    static const unsigned char head[0x15] = {0x48, 0x8d, 0x64, 0x24, 0x80, 0x6a, 0x00, 0xff, 0x15, 0x4b, 0,
                                             0,    0,    0x48, 0x8d, 0xa4, 0x24, 0x88, 0,    0,    0};
    memset(p, 0xcc, FDR_STUB_SIZE);
    memcpy(p, head, sizeof(head));
    p[6] = (unsigned char)i;
    unsigned n = sizeof(head);
    memcpy(p + n, FDR_ORIG(s) + s->op_len, tail);
    n += tail;
    p[n++] = 0xff;
    p[n++] = 0x25;
    int32_t d = (int32_t)(0x60 - (n + 4));
    memcpy(p + n, &d, 4);
    unsigned m = FDR_MINI;
    memcpy(p + m, FDR_ORIG(s), s->op_len);
    for (unsigned k = 0; k < 2; k++) {
        if (s->rip[k]) {
            d = (int32_t)((0x4c + 4 * k) - (FDR_MINI + s->rip[k] + 4));
            memcpy(p + FDR_MINI + s->rip[k], &d, 4);
            memcpy(p + 0x4c + 4 * k, &s->konst[k], 4);
        }
    }
    m += s->op_len;
    m += fdr_r11_store(p + m, 1, s->out_xmm, 0x74);
    if (s->second >= 0) {
        m += fdr_r11_store(p + m, 0, (unsigned)s->second, 0x80 + 0x10u * (unsigned)s->second);
    }
    p[m] = 0xc3;
    memcpy(p + 0x58, &common, 8);
    memcpy(p + 0x60, &back, 8);
}
/* The common entry's body (AT&T; the platform adds its prologue and the call of fdr_seen with (site, frame)
 * in its two first argument registers). Entered from a stub: [rsp] the stub's return address, [rsp+8] the
 * site; the function's rsp is that + 0x90 (the push, the red zone gap). After push rbp / mov rbp,rsp:
 * rbp + 0x98. */
#define FDR_ASM_SAVE                                                                                                      \
    " andq $-16,%rsp\n subq $0x180,%rsp\n"                                                                                \
    " movq %rax,0x20(%rsp)\n movq %rcx,0x28(%rsp)\n movq %rdx,0x30(%rsp)\n movq %rsi,0x38(%rsp)\n movq %rdi,0x40(%rsp)\n" \
    " movq %r8,0x48(%rsp)\n movq %r9,0x50(%rsp)\n movq %r10,0x58(%rsp)\n movq %r11,0x60(%rsp)\n"                          \
    " leaq 0x98(%rbp),%rax\n movq %rax,0x68(%rsp)\n movl 0x10(%rbp),%eax\n movl %eax,0x70(%rsp)\n"                        \
    " movups %xmm0,0x80(%rsp)\n movups %xmm1,0x90(%rsp)\n movups %xmm2,0xa0(%rsp)\n movups %xmm3,0xb0(%rsp)\n"            \
    " movups %xmm4,0xc0(%rsp)\n movups %xmm5,0xd0(%rsp)\n movups %xmm6,0xe0(%rsp)\n movups %xmm7,0xf0(%rsp)\n"            \
    " movups %xmm8,0x100(%rsp)\n movups %xmm9,0x110(%rsp)\n movups %xmm10,0x120(%rsp)\n movups %xmm11,0x130(%rsp)\n"      \
    " movups %xmm12,0x140(%rsp)\n movups %xmm13,0x150(%rsp)\n movups %xmm14,0x160(%rsp)\n movups %xmm15,0x170(%rsp)\n"    \
    " movq 8(%rbp),%rax\n addq $0x17,%rax\n movq %rsp,%r11\n callq *%rax\n"
#define FDR_ASM_RESTORE                                                                                                   \
    " movups 0x80(%rsp),%xmm0\n movups 0x90(%rsp),%xmm1\n movups 0xa0(%rsp),%xmm2\n movups 0xb0(%rsp),%xmm3\n"            \
    " movups 0xc0(%rsp),%xmm4\n movups 0xd0(%rsp),%xmm5\n movups 0xe0(%rsp),%xmm6\n movups 0xf0(%rsp),%xmm7\n"            \
    " movups 0x100(%rsp),%xmm8\n movups 0x110(%rsp),%xmm9\n movups 0x120(%rsp),%xmm10\n movups 0x130(%rsp),%xmm11\n"      \
    " movups 0x140(%rsp),%xmm12\n movups 0x150(%rsp),%xmm13\n movups 0x160(%rsp),%xmm14\n movups 0x170(%rsp),%xmm15\n"    \
    " movq 0x20(%rsp),%rax\n movq 0x28(%rsp),%rcx\n movq 0x30(%rsp),%rdx\n movq 0x38(%rsp),%rsi\n movq 0x40(%rsp),%rdi\n" \
    " movq 0x48(%rsp),%r8\n movq 0x50(%rsp),%r9\n movq 0x58(%rsp),%r10\n movq 0x60(%rsp),%r11\n"                          \
    " movq %rbp,%rsp\n popq %rbp\n retq\n"
/* fdr_seen for the common entry (referenced from its asm: kept). */
static void *const fdr_hook_calls[1] __attribute__((used)) = {(void *)fdr_seen};
/* Shared arm checks: fp_redirect armed, before the first admitted frame on the UI thread, the factors' known
 * answers. */
static int fdr_arm_ready(int mode) {
    if (mode != FDR_SHADOW && mode != FDR_REDIRECT) {
        fdr_stage = "mode";
        return 0;
    }
    if (!fr_installed || !stats.active || (boot_mode && boot_phase) || stats.issued ||
        GetCurrentThreadId() != ui_thread) {
        fdr_stage = "refused";
        return 0;
    }
    if (!fdr_selftest()) {
        fdr_stage = "kat";
        return 0;
    }
    for (unsigned i = 0; i < FDR_SITES; i++) {
        fdr_n[i] = fdr_diff[i] = 0;
    }
    fdr_ours = fdr_max_ulp = fdr_off = 0;
    return 1;
}

/* ---- Status and rows ---- */

/* key=max_ulp:differing:compared: a compared value's largest distance in ulps, its calls that differed, its calls */
static void fr_status_ulps(status_row *row, const char *key, int64_t max_ulp, int64_t differing,
                           int64_t compared) {
    status_key(row, key);
    status_append_i64(row, max_ulp);
    status_append_text(row, ":");
    status_append_i64(row, differing);
    status_append_text(row, ":");
    status_append_i64(row, compared);
}
/* key=hits,hits,...: the hit counters first..last, in their order */
static void fr_status_hit_list(status_row *row, const char *key, unsigned first, unsigned last) {
    status_key(row, key);
    for (unsigned hit = first; hit <= last; hit++) {
        if (hit > first) {
            status_append_text(row, ",");
        }
        status_append_i64(row, fr_hits[hit]);
    }
}
/* fr_status's fields installed= to comp_changed=, then each compared field (field=max_ulp:differing:compared) */
static void fr_status_calls(status_row *row) {
    static const char *const names[FR_LEN] = {"f0", "f4", "f24", "m",  "f0_out", "f4_out", "p0",
                                              "p4", "p8", "pc",  "w0", "w4",     "w8",     "wc"};
    status_uint(row, "installed", fr_installed);
    status_uint(row, "restored", fr_restored);
    status_text(row, "mode",
                fr_mode == FR_SHADOW     ? "shadow"
                : fr_mode == FR_REDIRECT ? "redirect"
                : fr_mode == FR_WRITER   ? "writer"
                                         : "off");
    status_text(row, "stage", fr_stage);
    status_i64(row, "calls", fr_calls);
    status_i64(row, "compared", fr_compared);
    status_i64(row, "load_compared", fr_load_compared);
    status_i64(row, "skipped", fr_skipped);
    status_i64(row, "unfinished", fr_unfinished);
    status_i64(row, "no_context", fr_no_context);
    status_i64(row, "orphans", fr_orphans);
    status_i64(row, "m_branch", fr_m_branch);
    status_i64(row, "v8_branch", fr_v8_branch);
    status_i64(row, "comp_changed", fr_comp_changed);
    for (unsigned f = 0; f < FR_LEN; f++) {
        fr_status_ulps(row, names[f], fr_max_ulp[f], fr_diff[f], fr_n[f]);
    }
}
/* fr_status's fields hits= to failures= */
static void fr_status_hits(status_row *row) {
    status_key(row, "hits");
    status_append_text(row, "g4:");
    status_append_i64(row, fr_hits[FR_HIT_G4]);
    status_append_text(row, ",g0:");
    status_append_i64(row, fr_hits[FR_HIT_G0]);
    status_append_text(row, ",m4:");
    status_append_i64(row, fr_hits[FR_HIT_M4]);
    status_append_text(row, ",m0:");
    status_append_i64(row, fr_hits[FR_HIT_M0]);
    status_i64(row, "params", fr_hits[FR_HIT_PARAMS]);
    status_i64(row, "params_flag", fr_hits[FR_HIT_PARAMS_FLAG]);
    status_i64(row, "v", fr_hits[FR_HIT_V]);
    status_i64(row, "mulps", fr_hits[FR_HIT_MULPS]);
    status_i64(row, "writer", fr_hits[FR_HIT_WRITER]);
    status_i64(row, "w_unread", fr_w_unread);
    status_i64(row, "w_written", fr_w_written);
    status_uint(row, "ids", fr_id_count);
    status_u64(row, "ticks", fr_ticks);
    status_i64(row, "records", fr_records < (LONG64)FR_RECORDS ? fr_records : (LONG64)FR_RECORDS);
    status_i64(row, "dropped", fr_dropped);
    status_u64(row, "scanned", fr_scanned);
    status_u64(row, "keyed", fr_keyed);
    status_u64(row, "rows", fr_emitted);
    status_i64(row, "failures", fr_failures);
}
/* fr_status's Windows sites (zeros on Linux, whose own code is the reference): the spline length per builder, the
 * handle length per site, the PointGuard angle, the highway splines (bl_hits: the arc length's calls by n = 100, 10,
 * other, and on a foreign vtable; aff: the affine knot weight), the velocity, the facing factor */
static void fr_status_sites(status_row *row) {
    fr_status_ulps(row, "len", fr_max_ulp[FR_LEN], fr_diff[FR_LEN], fr_n[FR_LEN]);
    fr_status_hit_list(row, "len_hits", FR_HIT_LEN0, FR_HIT_LEN1);
    status_i64(row, "len_written", fr_len_written);
    fr_status_ulps(row, "handle", fr_max_ulp[FR_HANDLE], fr_diff[FR_HANDLE], fr_n[FR_HANDLE]);
    fr_status_hit_list(row, "handle_hits", FR_HIT_HANDLE0, FR_HIT_HANDLE3);
    status_i64(row, "handle_written", fr_handle_written);
    fr_status_ulps(row, "pg", fr_max_ulp[FR_PG], fr_diff[FR_PG], fr_n[FR_PG]);
    status_i64(row, "pg_hits", fr_hits[FR_HIT_PG]);
    status_i64(row, "pg_written", fr_pg_written);
    fr_status_ulps(row, "bl", fr_max_ulp[FR_BL], fr_diff[FR_BL], fr_n[FR_BL]);
    fr_status_hit_list(row, "bl_hits", FR_HIT_BL100, FR_HIT_BL_FOREIGN);
    status_i64(row, "bl_written", fr_bl_written);
    fr_status_ulps(row, "aff", fr_max_ulp[FR_AFF], fr_diff[FR_AFF], fr_n[FR_AFF]);
    status_i64(row, "aff_hits", fr_hits[FR_HIT_AFF]);
    status_i64(row, "aff_written", fr_aff_written);
    fr_status_ulps(row, "vel", fr_max_ulp[FR_VEL], fr_diff[FR_VEL], fr_n[FR_VEL]);
    status_i64(row, "vel_hits", fr_hits[FR_HIT_VEL]);
    status_i64(row, "vel_written", fr_vel_written);
    fr_status_ulps(row, "fac", fr_max_ulp[FR_FAC], fr_diff[FR_FAC], fr_n[FR_FAC]);
    status_i64(row, "fac_hits", fr_hits[FR_HIT_FAC]);
    status_i64(row, "fac_written", fr_fac_written);
}
/* fr_status's solver fields (both platforms): sp= the point's max_ulp:differing:compared, native vs ours */
static void fr_status_solver(status_row *row) {
    status_text(row, "solver",
                fsp_mode == FSP_SHADOW     ? "shadow"
                : fsp_mode == FSP_REDIRECT ? "redirect"
                                           : "off");
    status_text(row, "sp_stage", fsp_stage);
    status_text(row, "sp_entry", !fsp_installed ? "-" : fsp_route ? "chain" : "own");
    status_i64(row, "sp_calls", fsp_calls);
    status_i64(row, "sp_ours", fsp_ours);
    fr_status_ulps(row, "sp", fsp_max_ulp, fsp_diff, fsp_n);
    status_i64(row, "sp_order", fsp_order);
    status_i64(row, "sp_move", fsp_move);
    status_i64(row, "sp_invalid", fsp_invalid);
    status_i64(row, "sp_x0", fsp_x0);
    status_i64(row, "sp_nocopy", fsp_nocopy);
}
/* fr_status's drone factor fields (both): dr= over the four sites, then name:differing/compared per site;
 * dr_ours the results written, dr_off the calls after the gate stopped (native kept) */
static void fr_status_drones(status_row *row) {
    LONG64 dn = 0;
    LONG64 dd = 0;
    for (unsigned i = 0; i < FDR_SITES; i++) {
        dn += fdr_n[i];
        dd += fdr_diff[i];
    }
    status_text(row, "drones",
                fdr_mode == FDR_SHADOW     ? "shadow"
                : fdr_mode == FDR_REDIRECT ? "redirect"
                                           : "off");
    status_text(row, "dr_stage", fdr_stage);
    fr_status_ulps(row, "dr", fdr_max_ulp, dd, dn);
    status_key(row, "dr_sites");
    for (unsigned i = 0; i < FDR_SITES; i++) {
        if (i > 0) {
            status_append_text(row, ",");
        }
        status_append_text(row, fdr_sites[i].name);
        status_append_text(row, ":");
        status_append_i64(row, fdr_diff[i]);
        status_append_text(row, "/");
        status_append_i64(row, fdr_n[i]);
    }
    status_i64(row, "dr_ours", fdr_ours);
    status_i64(row, "dr_off", fdr_off);
}
static int fr_status(char *out, size_t cap) {
    status_row row = status_begin(out, cap);
    fr_status_calls(&row);
    fr_status_hits(&row);
    fr_status_sites(&row);
    fr_status_solver(&row);
    fr_status_drones(&row);
    return status_end(&row); /* cut anywhere: no row */
}
static void fr_hex(char *out, const unsigned char *bytes, size_t n) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 15];
    }
    out[n * 2] = 0;
}
/* key=w,w,...: 32-bit words (float bits) as 8 hexadecimal digits each; FR_ROW_WORDS takes an array's own count. */
static void fr_row_words(status_row *row, const char *key, const uint32_t *words, size_t count) {
    status_key(row, key);
    for (size_t i = 0; i < count; i++) {
        if (i > 0) {
            status_append_text(row, ",");
        }
        status_append_hex_digits(row, words[i], 8);
    }
}
#define FR_ROW_WORDS(row, key, words) fr_row_words((row), (key), (words), sizeof(words) / sizeof((words)[0]))
/* The fields every row starts with: the row, the record, its kind, tick, ship key, ordinal and thread. */
static void fr_row_head(status_row *row, const char *kind, uint64_t index, uint64_t at, const fr_record_t *r,
                        uint64_t key, uint64_t ordinal) {
    status_u64(row, "index", index);
    status_u64(row, "record", at);
    status_text(row, "kind", kind);
    status_u64(row, "tick", r->tick);
    status_hex64(row, "key", key);
    status_u64(row, "ordinal", ordinal);
    status_text(row, "thread", r->thread ? "other" : "ui");
}
/* A params row: the first call's inputs and results, the slot's windows before and after it. */
static void fr_row_params(status_row *row, const fr_record_t *r) {
    char pre0[2 * FR_WINDOW + 1];
    char post0[2 * FR_WINDOW + 1];
    char pre1[2 * FR_WINDOW + 1];
    char post1[2 * FR_WINDOW + 1];
    fr_hex(pre0, r->pre, FR_WINDOW);
    fr_hex(post0, r->post, FR_WINDOW);
    fr_hex(pre1, r->pre + FR_WINDOW, FR_WINDOW);
    fr_hex(post1, r->post + FR_WINDOW, FR_WINDOW);
    status_uint(row, "flag", r->flag);
    status_flag(row, "v_path", r->pseen & FR_PSEEN_V);
    status_flag(row, "mulps", r->pseen & FR_PSEEN_MULPS);
    status_hex_digits(row, "d", r->pd, 8);
    status_hex_digits(row, "k", r->pk, 8);
    FR_ROW_WORDS(row, "v", r->pv);
    FR_ROW_WORDS(row, "cur", r->pcur);
    FR_ROW_WORDS(row, "ours", r->pours);
    status_text(row, "pre0", pre0);
    status_text(row, "post0", post0);
    status_text(row, "pre100", pre1);
    status_text(row, "post100", post1);
}
/* The first call's last writer call (writer=calls:same slot): A, D, multipliers, table (scale,K,clamp),
 * p (present:bits), the five virtuals, native's +0x0..+0xc right after it and ours. */
static void fr_row_writer(status_row *row, const fr_record_t *r) {
    const fr_w_in *w = &r->w_in;
    status_key(row, "writer");
    status_append_uint(row, r->wn);
    status_append_text(row, ":");
    status_append_uint(row, r->wsame);
    FR_ROW_WORDS(row, "wa", w->a);
    FR_ROW_WORDS(row, "wd", w->d);
    FR_ROW_WORDS(row, "wm", w->dm);
    status_key(row, "wt");
    status_append_hex_digits(row, w->t_scale, 8);
    status_append_text(row, ",");
    status_append_hex_digits(row, w->k, 8);
    status_append_text(row, ",");
    status_append_hex_digits(row, w->t_clamp, 8);
    status_key(row, "wp");
    status_append_uint(row, w->has_p);
    status_append_text(row, ":");
    status_append_hex_digits(row, w->p, 8);
    FR_ROW_WORDS(row, "wr", w->r);
    FR_ROW_WORDS(row, "wnative", r->w_native);
    FR_ROW_WORDS(row, "wours", r->w_ours);
}
/* key=a,b,c,flag,native,ours,pre of one M call (0: m4, 1: m0). */
static void fr_row_m(status_row *row, const char *key, const fr_record_t *r, unsigned m) {
    status_key(row, key);
    status_append_hex_digits(row, r->m_a[m], 8);
    status_append_text(row, ",");
    status_append_hex_digits(row, r->m_b[m], 8);
    status_append_text(row, ",");
    status_append_hex_digits(row, r->m_c[m], 8);
    status_append_text(row, ",");
    status_append_uint(row, r->m_flag[m]);
    status_append_text(row, ",");
    status_append_hex_digits(row, r->m_native[m], 8);
    status_append_text(row, ",");
    status_append_hex_digits(row, r->m_ours[m], 8);
    status_append_text(row, ",");
    status_append_hex_digits(row, r->m_pre[m], 8);
}
/* A compare row: the getter's inputs, native's and our results, M per call. */
static void fr_row_compare(status_row *row, const fr_record_t *r) {
    char vec[2 * sizeof(r->vec) + 1];
    char buf[2 * sizeof(r->buf) + 1];
    fr_hex(vec, r->vec, sizeof(r->vec));
    fr_hex(buf, r->buf, sizeof(r->buf));
    status_hex(row, "seen", r->seen);
    status_hex_digits(row, "ca", r->ca, 8);
    status_hex_digits(row, "cb", r->cb, 8);
    status_hex_digits(row, "g4", r->g4, 8);
    status_hex_digits(row, "g0", r->g0, 8);
    status_hex_digits(row, "w", r->w, 8);
    status_text(row, "vec", vec);
    status_text(row, "buf", buf);
    FR_ROW_WORDS(row, "native", r->native);
    FR_ROW_WORDS(row, "ours", r->ours);
    status_hex_digits(row, "v8", r->v8, 8);
    status_hex_digits(row, "v12", r->v12, 8);
    fr_row_m(row, "m4", r, 0);
    fr_row_m(row, "m0", r, 1);
}
/* The index-th row, in record order, of a watched ship: inputs, native and our results (float bits), M per
 * call (a,b,c,flag,native,ours,pre; zeros when that M did not run). Asked in order from 0 (the probe's
 * cursor); only after admission, when the saved identities are sealed and the load's records can be keyed. */
static int fr_row(uint64_t index, char *out, size_t cap) {
    if (stats.issued < 1 || index != fr_emitted) {
        return 0;
    }
    const LONG64 count = InterlockedCompareExchange64(&fr_records, 0, 0);
    while (fr_scan < FR_RECORDS && (LONG64)fr_scan < count) {
        const fr_record_t *r = &fr_ring[fr_scan];
        if (InterlockedCompareExchange64((volatile LONG64 *)&r->ready, 0, 0) != (LONG64)fr_scan + 1) {
            return 0; /* still being written */
        }
        const uint64_t at = fr_scan++;
        ++fr_scanned;
        uint64_t key = r->key;
        unsigned klass = WORLD_KEY_SAVED;
        int watched = -1;
        if (!key) {
            key = world_identity_key(r->runtime, &klass);
        }
        if (!key || klass != WORLD_KEY_SAVED) {
            continue;
        }
        ++fr_keyed;
        for (unsigned i = 0; i < fr_id_count; i++) {
            if (fr_ids[i] == key) {
                watched = (int)i;
            }
        }
        if (watched < 0) {
            continue;
        }
        if (fr_ordinal_tick[watched] != r->tick) {
            fr_ordinal_tick[watched] = r->tick;
            fr_ordinals[watched] = 0;
        }
        const uint64_t ordinal = fr_ordinals[watched]++;
        status_row row = status_begin(out, cap);
        if (r->kind == FR_KIND_PARAMS) {
            fr_row_head(&row, "params", index, at, r, key, ordinal);
            fr_row_params(&row, r);
            fr_row_writer(&row, r);
        } else {
            fr_row_head(&row, "compare", index, at, r, key, ordinal);
            fr_row_compare(&row, r);
        }
        if (!status_fits(&row)) {
            return 0; /* cut: not counted as a row */
        }
        ++fr_emitted;
        return status_end(&row);
    }
    return 0;
}
static int fr_lua_mode(const char *text, size_t length) {
    if (text && length == 6 && !memcmp(text, "shadow", 6)) {
        return FR_SHADOW;
    }
    if (text && length == 6 && !memcmp(text, "writer", 6)) {
        return FR_WRITER;
    }
    return text && length == 8 && !memcmp(text, "redirect", 8) ? FR_REDIRECT : -1;
}
