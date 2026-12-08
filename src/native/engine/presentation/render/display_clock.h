/* Display clock: effects and glows animate in every drawn frame, not once a step.
 * In lockstep the game time moves once a step, so what X4 animates from it stood still in 40-50% of frames.
 * For one call of an audited draw, the drawing thread's game time is the frame's display time, then back.
 * The main thread's draw gets the same time and a matching render delta for the shader animation.
 * Turn on: native_gate_display_clock = true, or {slots} for those clients only (on in every session).
 * Limits: audited draws only (effects, glows); ships, zones, engines, highways, maps stay on the step's time.
 * History: docs/native/history/display_clock.md */

/* Entry points (the Lua surface is presentation/render/lua/display_clock_lua.h).
 *   dclk_arm(on)                    gate.display_clock(0|1): UI thread, before the start
 *   dclk_frame_enter(), _leave()    presentation/render/render_rng.h: MoveWorker, around X4's slot 10 render
 *   dclk_enter_call(), _leave_call  fxc_draw_counter (the effect draw) and the glow wrapper, both here
 *   dclk_vt_swap(slot, want, put)   fxc_draw_use: the effect draw's vtable slot
 *   fxc_draw_use(who, on)           dclk_arm and diagnostics/watches/fx_clock.h fxc_arm: hold or release
 *                                   the effect draw slot
 *   fxc_draw_counter(...)           called by X4 for every effect draw (slot 693) while a user holds the slot
 *   dclk_begin_sync()               called by X4: BeginThreadedRenderFrame's call of SyncThreadGameTime
 *   dclk_main_restore()             core/gate.c after FrameTick's draw; render_midstep.h after its draw
 *   dclk_status(out, capacity)      gate.display_clock_status(): the DISPLAY_CLOCK row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_display_clock   true (default) | {slots}: those clients only; needs native_gate_render_fps.
 * No stop reason: a refusal at arming leaves X4's times as they are. */

/* ---- Named draws and their sites ---- */

#define DCLK_GLOW_VT 0x2b32718u /* XGfx::GlowRenderParam */
#define DCLK_GLOW_SLOT 6u
#define DCLK_GLOW_FN 0xf54980u
enum {
    DCLK_EFFECT,
    DCLK_GLOW,
    DCLK_SITES
};
/* int: the half of the render lists the main thread draws (slot 10 writes the other) */
#define DCLK_LIST_INDEX 0x6b66280u
#define DCLK_RENDER_DELTA 0x6adfb88u /* float g_RenderRealDelta */
/* BeginThreadedRenderFrame's call of SyncThreadGameTime (after it set the render delta) */
#define DCLK_SYNC_SITE 0xfa2404u
#define DCLK_SYNC_FN 0x14b8e20u /* TimerBase::SyncThreadGameTime */

/* ---- State ---- */

/* The display time of each half of the render lists: the MoveWorker writes, the main thread reads. */
static double dclk_half_d[2];
static uint64_t dclk_half_frame[2];
/* The main thread's draw: main thread only. */
static double dclk_main_last = -1.0, dclk_main_saved, dclk_main_given_d;
static float dclk_main_delta_saved;
static double *dclk_main_slot;
static int dclk_main_set;
static uint64_t dclk_main_draws, dclk_main_given, dclk_main_x4_zero, dclk_main_our_zero, dclk_main_restored;
/* The call site's stub: UI thread at arming. */
static unsigned char *dclk_page;
static unsigned char dclk_site_was[5], dclk_site_now[5];
static int dclk_sites_installed;
static int (*dclk_main_test)(void); /* tests: 1 the main thread */
static void (*dclk_sync_test)(void); /* tests: in place of SyncThreadGameTime */
static int dclk_mode; /* UI thread at arming */
/* The frame's display time and its counters: the MoveWorker in slot 10. */
static double dclk_step_t = -1.0, dclk_dt, dclk_last = -1.0, dclk_frame_t, dclk_frame_d, dclk_frame_s;
static uint64_t dclk_step_tick;
static int dclk_frame_valid;
static uint64_t dclk_frames, dclk_moved, dclk_still, dclk_back, dclk_clamped, dclk_calls[DCLK_SITES],
        dclk_given[DCLK_SITES];
static double (*dclk_offset_test)(void); /* tests */
/* The glow draw's vtable slot: UI thread at arming. */
typedef void *(*dclk_glow_fn)(void *self, void *out, double t);
static dclk_glow_fn dclk_glow_original;
static int dclk_glow_installed;

/* ---- The frame's display time (slot 10) ---- */

/* One slot 10 call (presentation/render/render_rng.h, before X4's render): this frame's display time. */
static void dclk_frame_enter(void) {
    dclk_frame_valid = 0;
    if (!dclk_mode) {
        return;
    }
    const double *now = animc_now();
    if (!now || !isfinite(*now)) {
        return;
    }
    const double t = *now;
    const uint64_t tick = stats.issued;
    if (dclk_step_t < 0 || t < dclk_step_t - 1.0 || t - dclk_step_t > 1.0) {
        /* a load, a jump */
        dclk_step_t = t;
        dclk_step_tick = tick;
        dclk_dt = 0;
        dclk_last = -1.0;
    } else if (t < dclk_step_t) {
        /* a thread time a little behind the last step's: the frame is held below */
    } else if (tick != dclk_step_tick) {
        /* a step: what it advanced (0 paused) */
        dclk_dt = t - dclk_step_t;
        dclk_step_t = t;
        dclk_step_tick = tick;
    }
    double s = dclk_offset_test ? dclk_offset_test() : rdisp_display_offset();
    if (!isfinite(s)) {
        s = 0;
    }
    if (s < -1) {
        s = -1; /* 'interpolate' (the default motion): the world is drawn between the last two steps, s - 1 */
    }
    if (s > 1) {
        s = 1;
    }
    double d = t + s * dclk_dt;
    if (d > t + dclk_dt) {
        d = t + dclk_dt;
        ++dclk_clamped;
    }
    if (d < t - dclk_dt) {
        d = t - dclk_dt;
        ++dclk_clamped;
    }
    if (dclk_last >= 0) {
        if (d < dclk_last) {
            /* held: a drawn frame's time never goes back (back= counts the holds) */
            ++dclk_back;
            d = dclk_last;
        }
        if (d > dclk_last) {
            ++dclk_moved;
        } else {
            ++dclk_still;
        }
    }
    dclk_last = d;
    dclk_frame_t = t;
    dclk_frame_d = d;
    dclk_frame_s = s;
    dclk_frame_valid = 1;
    ++dclk_frames;
    int idx = 0; /* the half this slot 10 call writes: the main thread draws it after its next flip */
    if (sample_read(X4P(DCLK_LIST_INDEX), &idx, 4)) {
        dclk_half_d[(idx ^ 1) & 1] = d;
        dclk_half_frame[(idx ^ 1) & 1] = dclk_frames;
    }
}
/* After X4's render in slot 10: no display time until the next call. */
static void dclk_frame_leave(void) {
    dclk_frame_valid = 0;
}

/* ---- A named draw ---- */

/* In a named draw, the thread's game time becomes the frame's display time for the call.
 * 1 when given, put back by dclk_leave_call. 0 when left as it is: off, not slot 10's drawing thread, or the
 * time is not the frame's. */
static int dclk_enter_call(unsigned site, double **slot, double *saved) {
    if (!dclk_mode || site >= DCLK_SITES) {
        return 0;
    }
    ++dclk_calls[site];
    if (!dclk_frame_valid || GetCurrentThreadId() != ui_thread ||
        !InterlockedCompareExchange(&render_rng_in_slot, 0, 0)) {
        return 0;
    }
    double *now = animc_now();
    if (!now || *now != dclk_frame_t) {
        return 0; /* another module moved the time for this call (the animation clock) */
    }
    *saved = *now;
    *now = dclk_frame_d;
    *slot = now;
    ++dclk_given[site];
    return 1;
}
/* The thread's game time back after the call. */
static void dclk_leave_call(double *slot, double saved) {
    if (slot) {
        *slot = saved;
    }
}
/* X4's glow draw, on the frame's display time. */
static void *dclk_glow_wrapper(void *self, void *out, double t) {
    double *slot = NULL, saved = 0;
    const int given = dclk_enter_call(DCLK_GLOW, &slot, &saved);
    void *r = dclk_glow_original(self, out, t);
    if (given) {
        dclk_leave_call(slot, saved);
    }
    return r;
}

/* ---- The main thread's draw (stage 3) ---- */

/* Called by X4 at BeginThreadedRenderFrame's call of SyncThreadGameTime, on the main thread: FrameTick's
 * draw, the midstep's draw, a graphics change. X4 has set the render delta and synced the thread's game time.
 * The half it draws next is the one the list index names after the flip. For that draw the main thread's game
 * time is the half's display time and the render delta its advance since the last draw.
 * dclk_main_restore puts both back after the draw and present. */
static void dclk_begin_sync(void) {
    if (dclk_sync_test) {
        dclk_sync_test();
    } else {
        ((void (*)(void))(void *)X4P(DCLK_SYNC_FN))();
    }
    const int main = dclk_main_test ? dclk_main_test() : GetCurrentThreadId() == main_thread;
    if (!dclk_mode || !main) {
        return;
    }
    ++dclk_main_draws;
    dclk_main_set = 0;
    int idx = 0;
    double *now = animc_now();
    float delta = 0;
    if (!now || !sample_read(X4P(DCLK_LIST_INDEX), &idx, 4) ||
        !sample_read(X4P(DCLK_RENDER_DELTA), &delta, 4) || !dclk_half_frame[idx & 1]) {
        return;
    }
    const double d = dclk_half_d[idx & 1], t = *now;
    if (!isfinite(d) || fabs(d - t) > 1.0) {
        return; /* not this time's half (a load, a jump) */
    }
    const float ours = dclk_main_last >= 0 && d >= dclk_main_last && d - dclk_main_last < 1.0
                               ? (float)(d - dclk_main_last)
                               : delta;
    if (delta == 0.0f) {
        ++dclk_main_x4_zero;
    }
    if (ours == 0.0f) {
        ++dclk_main_our_zero;
    }
    float *delta_at = (float *)(void *)X4P(DCLK_RENDER_DELTA);
    dclk_main_slot = now;
    dclk_main_saved = t;
    dclk_main_delta_saved = delta;
    dclk_main_given_d = d;
    *now = d;
    *delta_at = ours;
    ++dclk_main_given;
    dclk_main_last = d;
    dclk_main_set = 1;
}
/* After the main thread's draw and present, FrameTick's or the midstep's: X4's values back. */
static void dclk_main_restore(void) {
    if (!dclk_main_set) {
        return;
    }
    const int main = dclk_main_test ? dclk_main_test() : GetCurrentThreadId() == main_thread;
    if (!main) {
        return;
    }
    dclk_main_set = 0;
    if (dclk_main_slot && *dclk_main_slot == dclk_main_given_d) {
        *dclk_main_slot = dclk_main_saved;
    }
    float *delta_at = (float *)(void *)X4P(DCLK_RENDER_DELTA);
    *delta_at = dclk_main_delta_saved;
    ++dclk_main_restored;
}

/* ---- Patches ---- */

/* A vtable slot of X4's: from want to put (pinned: it holds want). 1 when it holds put. */
static int dclk_vt_swap(void **slot, void *want, void *put) {
    void *was = NULL;
    if (!sample_read(slot, &was, 8)) {
        return 0;
    }
    if (was == put) {
        return 1;
    }
    if (was != want) {
        return 0;
    }
    DWORD old = 0, ignored = 0;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    const int ok = InterlockedCompareExchangePointer(slot, put, want) == want;
    VirtualProtect(slot, 8, old, &ignored);
    return ok;
}
/* A page our stub fits on, within a rel32 call's reach of the patched site. */
static unsigned char *dclk_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4P(DCLK_SYNC_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t dd = (intptr_t)p - (intptr_t)(X4P(DCLK_SYNC_SITE));
            if (dd > INT32_MIN / 2 && dd < INT32_MAX / 2) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
/* determinism/attention/view_points/view_points.h */
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n);
/* BeginThreadedRenderFrame's call of SyncThreadGameTime goes through a stub to dclk_begin_sync; on = 0 puts
 * it back. Not FrameTick's own bytes: the midstep and the parked frames pin those. */
static int dclk_sites(int on) {
    if (on == dclk_sites_installed) {
        return 1;
    }
    if (!on) {
        if (!view_cas_bytes(DCLK_SYNC_SITE, dclk_site_now, dclk_site_was, 5)) {
            return 0;
        }
        dclk_sites_installed = 0;
        return 1;
    }
    const unsigned char *at = X4P(DCLK_SYNC_SITE);
    int32_t rel = 0;
    if (at[0] != 0xe8) {
        return 0;
    }
    memcpy(&rel, at + 1, 4);
    if (X4REL(DCLK_SYNC_SITE + 5u, rel) != DCLK_SYNC_FN) {
        return 0;
    }
    memcpy(dclk_site_was, at, 5);
    if (!dclk_page && !(dclk_page = dclk_alloc_page())) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(dclk_page, 0x1000, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(dclk_page, 0xcc, 0x1000);
    const void *target = (const void *)dclk_begin_sync;
    dclk_page[0] = 0x48;
    dclk_page[1] = 0xb8;
    memcpy(dclk_page + 2, &target, 8);
    dclk_page[10] = 0xff;
    dclk_page[11] = 0xe0; /* mov rax,target; jmp rax */
    if (!VirtualProtect(dclk_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), dclk_page, 0x1000);
    const int32_t nrel = (int32_t)((intptr_t)dclk_page - (intptr_t)(X4P(DCLK_SYNC_SITE) + 5));
    dclk_site_now[0] = 0xe8;
    memcpy(dclk_site_now + 1, &nrel, 4);
    if (!view_cas_bytes(DCLK_SYNC_SITE, dclk_site_was, dclk_site_now, 5)) {
        return 0;
    }
    dclk_sites_installed = 1;
    return 1;
}
/* ---- The effect draw slot (shared with diagnostics/watches/fx_clock.h) ---- */

#define FXC_EFFECT_VT 0x2c39778u /* U::EffectObject */
#define FXC_DRAW_SLOT 693u /* U::EffectObject's draw */
#define FXC_DRAW_FN 0xd79d40u
/* X4's draw and the swapped entry. */
typedef void (*fxc_draw_fn)(void *self, uint64_t a2, uint64_t a3, float a4, float a5, uint64_t a6);
static fxc_draw_fn fxc_draw_original;
static void **fxc_draw_slot;
/* The fx clock diagnostic's arming (UI thread); the counter reads it. */
static int fxc_armed;
/* The diagnostic's count of one effect draw, in diagnostics/watches/fx_clock.h. */
static void fxc_draw_note(void *self);
/* The effect's draw: the display clock's time for the call, the counter when armed, then X4's draw. */
static void fxc_draw_counter(void *self, uint64_t a2, uint64_t a3, float a4, float a5, uint64_t a6) {
    double *slot = NULL, saved = 0;
    const int given = dclk_enter_call(DCLK_EFFECT, &slot, &saved);
    if (fxc_armed) {
        fxc_draw_note(self);
    }
    fxc_draw_original(self, a2, a3, a4, a5, a6);
    if (given) {
        dclk_leave_call(slot, saved);
    }
}
/* The vtable slot, held while any user wants it (the diagnostic, the display clock): swapped in at the first
 * user, put back after the last. 1 when in the asked state. */
static unsigned fxc_draw_users;
static int fxc_draw_use(unsigned who, int on) {
    void **slot = (void **)(X4P(FXC_EFFECT_VT) + FXC_DRAW_SLOT * 8u);
    const unsigned users = on ? fxc_draw_users | who : fxc_draw_users & ~who;
    if (users && !fxc_draw_slot) {
        fxc_draw_original = (fxc_draw_fn)(void *)X4P(FXC_DRAW_FN);
        if (!dclk_vt_swap(slot, (void *)X4P(FXC_DRAW_FN), (void *)fxc_draw_counter)) {
            return 0;
        }
        fxc_draw_slot = slot;
    } else if (!users && fxc_draw_slot) {
        if (!dclk_vt_swap(slot, (void *)fxc_draw_counter, (void *)X4P(FXC_DRAW_FN))) {
            return 0;
        }
        fxc_draw_slot = NULL;
    }
    fxc_draw_users = users;
    return 1;
}
#define FXC_DRAW_USER_FX 1u
#define FXC_DRAW_USER_CLOCK 2u

/* ---- Arming ---- */

/* gate.display_clock(1) on, (0) off. 1: as asked. */
static int dclk_arm(int on) {
    void **glow = (void **)(X4P(DCLK_GLOW_VT) + DCLK_GLOW_SLOT * 8u);
    if (on) {
        if (dclk_mode) {
            return 1;
        }
        if (!fxc_draw_use(FXC_DRAW_USER_CLOCK, 1)) {
            return 0;
        }
        dclk_glow_original = (dclk_glow_fn)(void *)X4P(DCLK_GLOW_FN);
        if (!dclk_vt_swap(glow, (void *)X4P(DCLK_GLOW_FN), (void *)dclk_glow_wrapper)) {
            fxc_draw_use(FXC_DRAW_USER_CLOCK, 0);
            return 0;
        }
        dclk_glow_installed = 1;
        if (!dclk_sites(1)) {
            dclk_vt_swap(glow, (void *)dclk_glow_wrapper, (void *)X4P(DCLK_GLOW_FN));
            dclk_glow_installed = 0;
            fxc_draw_use(FXC_DRAW_USER_CLOCK, 0);
            return 0;
        }
        dclk_step_t = -1.0;
        dclk_last = -1.0;
        dclk_main_last = -1.0;
        dclk_half_frame[0] = dclk_half_frame[1] = 0;
        dclk_mode = 1;
        return 1;
    }
    if (!dclk_mode) {
        return 1;
    }
    dclk_mode = 0;
    if (dclk_glow_installed && dclk_vt_swap(glow, (void *)dclk_glow_wrapper, (void *)X4P(DCLK_GLOW_FN))) {
        dclk_glow_installed = 0;
    }
    dclk_sites(0);
    fxc_draw_use(FXC_DRAW_USER_CLOCK, 0);
    return !dclk_glow_installed;
}

/* ---- Status ---- */

/* The DISPLAY_CLOCK row. */
static int dclk_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode", dclk_mode ? "on" : "off");
    status_key(&row, "frames");
    status_append_u64(&row, dclk_frames);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_moved);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_still);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_back);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_clamped);
    status_fixed(&row, "dt", dclk_dt, 6);
    status_fixed(&row, "s", dclk_frame_s, 4);
    status_key(&row, "effect");
    status_append_u64(&row, dclk_calls[DCLK_EFFECT]);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_given[DCLK_EFFECT]);
    status_key(&row, "glow");
    status_append_u64(&row, dclk_calls[DCLK_GLOW]);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_given[DCLK_GLOW]);
    status_key(&row, "main");
    status_append_u64(&row, dclk_main_draws);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_main_given);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_main_x4_zero);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_main_our_zero);
    status_append_text(&row, "/");
    status_append_u64(&row, dclk_main_restored);
    status_int(&row, "sites", dclk_sites_installed);
    return status_end(&row);
}
