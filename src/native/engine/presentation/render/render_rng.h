/* Render RNG: X4's render step runs on its own random word, so drawing takes no simulation numbers.
 * X4 draws about 150 thread-RNG steps per drawn frame, as a function of what the camera sees, on the word the
 * simulation uses right after. The module wraps the render step (VBI slot 10) and swaps in a private word.
 * The wrapper is also where every display-only module enters and leaves around X4's render.
 * Turn on: native_gate_render_rng_split = true (on in every session); 'observe' counts without the swap.
 * Limits: universe IDs that the render walk creates are counted, not split.
 * History: docs/native/history/render_rng.md */

/* Entry points (callers in core/gate.c; the Lua surface is presentation/render/lua/render_rng_lua.h).
 *   render_rng_arm(mode)            gate.render_rng_split: before the first step (UI thread); a rerun after a
 *                                   loading-UI reload succeeds
 *   render_rng_move(self)           called by X4: GameRender's vtable slot 1 (VBI slot 10), every frame
 *   render_rng_check()              every gate tick: a lost entry or a foreign patch stops the gate (90)
 *   render_rng_restore()            at the stop
 *   render_rng_status(out, cap)     gate.render_rng_split_status: RENDER_RNG_SPLIT_STOP
 * render_rng_in_slot, render_rng_installed, render_rng_mode and render_rng_active are read by many modules.
 */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_render_rng_split   true (default) | 'observe': the draws of slot 10 counted on the caller's
 *                                  word */

/* ---- X4 code this module needs ---- */

#define RENDER_RNG_ENTRY 0x2c8ac10u        /* X4::GameRender vtable 0x2c8ac08 slot 1 */
#define RENDER_RNG_MOVE 0x121c1f0u
#define RENDER_RNG_CLIENT_ENTRY 0x2c8abe0u /* X4::GameClient render bank (framediet camera context) */
#define RENDER_RNG_CLIENT 0x122bfc0u
#define RENDER_RNG_CAMERA_ENTRY 0x2bae1b8u /* U::Camera slot 3 Render */
#define RENDER_RNG_CAMERA 0x983160u
#define RENDER_RNG_ID_MAP 0x6cf1500u
#define RENDER_RNG_DOMAIN 0x58344c52454e4452ULL /* "X4LRENDR" */
#define RENDER_RNG_STEP_BOUND 65536u
enum {
    RENDER_RNG_OFF,
    RENDER_RNG_SPLIT,
    RENDER_RNG_OBSERVE
};
typedef void (*render_rng_fn)(void *);

/* ---- Hooks the wrapper calls (each display module enters in order and leaves in reverse) ---- */

/* Presentation prediction (players/input/pilot_predict.h): a scoped, render-only
 * pose substitution around the original slot 10; inert unless armed. */
static int predict_present_enter(void);
static void predict_present_leave(int entered);
/* Display transforms between two steps (presentation/render/render_display.h): the step's sample first, then
 * after the predictor's entry the frame's offsets; undone before the predictor's exit. */
static void rdisp_sample(void);
static int rdisp_enter(void);
static void rdisp_leave(int entered);
/* The camera's view bank follows the presented own ship (render_display.h). */
static int rdisp_follow_enter(int displayed);
static void rdisp_follow_leave(int entered);
/* The other cameras (a cutscene's, the comm monitor's) follow a displaced object they hang from. */
static int rdisp_others_enter(void);
static void fxc_render(void);   /* diagnostics/watches/fx_clock.h */
static void dclk_frame_enter(void);
static void dclk_frame_leave(void);   /* presentation/render/display_clock.h */
static void mwatch_render(void);   /* diagnostics/watches/map_watch.h */
static void rdisp_others_leave(int entered);
/* Bullets drawn moving between the steps (render_shots.h): the step's sample after rdisp_sample, the swaps
 * after the other cameras; the HUD radar's camera turned with the drawn own ship (render_radar.h). */
static void rshot_sample(void);
static int rshot_enter(void);
static void rshot_leave(int entered);
static int rradar_enter(void);
static void rradar_leave(int entered);
/* This client's own guns at its latest aim, not the replayed one (pilot_aim_present.h): last in, first out. */
static int paimp_enter(void);
static void paimp_leave(int entered);
/* People on foot drawn moving between the steps, and the per-frame walk trace (render_foot.h): the sample
 * after rshot_sample, the swaps after rshot_enter, the frame's row after the original. */
static void rfoot_sample(void);
static int rfoot_enter(void);
static void rfoot_leave(int entered);
static void rfoot_frame(void);
/* What moves on screen frame by frame (render_smooth.h, a diagnostic): the sample before rshot_sample takes
 * the bullet notes; the frame's reading right before the original. Reads only. */
static void rsm_sample(void);
static void rsm_frame(void);
/* Slot 10 inside the presentation scope (players/slots/pilot_present.h); the original alone when off. */
static void pres_render_call(render_rng_fn original, void *self);

/* ---- State ---- */

/* Armed: the UI thread at arming, the main thread at the check and the stop (interlocked). */
static volatile LONG render_rng_active;
/* Inside VBI slot 10 (GameRender::Move: UI, animation, every camera): the frame thread is
 * rendering, not simulating. Read by counters that separate presentation callers. */
__attribute__((used)) static volatile LONG render_rng_in_slot;
static int render_rng_mode, render_rng_installed, render_rng_restored;
/* The private word and the wrapper's counters: the MoveWorker only, inside slot 10. */
static uint64_t render_rng_state; /* private render word, persists across frames */
static uint64_t render_rng_calls, render_rng_steps, render_rng_unknown, render_rng_ids, render_rng_foreign;
static uint64_t render_rng_frame = UINT64_MAX, render_rng_frame_calls, render_rng_frame_steps,
                render_rng_frame_ids;
static uint64_t render_rng_entry, render_rng_exit;
static volatile LONG64 render_rng_failures;
static const char *render_rng_stage = "idle";

/* ---- X4's generator ---- */

/* X4's generator step (Random::*State; tools/dev/rng_steps.c). */
static uint64_t render_rng_step(uint64_t v) {
    v = v * 0x5851f42d4c957f2dULL + 0x14057b7ef767814fULL;
    return (v >> 30) | (v << 34);
}
static uint64_t render_rng_distance(uint64_t from, uint64_t to) {
    for (uint64_t n = 0; n <= RENDER_RNG_STEP_BOUND; n++) {
        if (from == to) {
            return n;
        }
        from = render_rng_step(from);
    }
    return UINT64_MAX;
}

/* ---- The slot-10 wrapper ---- */

static int scl_ring_enter(void);
static void
scl_ring_leave(int entered);   /* presentation/ui/scan_long.h: slot 1's charge ring by the display clock */
static void render_rng_execute(render_rng_fn original, void *self, volatile uint64_t *word,
                               const volatile uint64_t *inserts) {
    const int split = render_rng_mode == RENDER_RNG_SPLIT;
    const uint64_t caller = *word, start = split ? render_rng_state : caller, ids = inserts ? *inserts : 0;
    volatile uint64_t after = start;
    if (stats.issued != render_rng_frame) {
        render_rng_frame = stats.issued;
        render_rng_frame_calls = render_rng_frame_steps = render_rng_frame_ids = 0;
    }
    render_rng_entry = caller;
    ++render_rng_calls;
    ++render_rng_frame_calls;
    LARGE_INTEGER slot_begin, slot_end;
    QueryPerformanceCounter(&slot_begin); /* slot 10's time (gate.render_split) */
    rdisp_sample();
    rsm_sample();
    rshot_sample();
    rfoot_sample();
    const int presented = predict_present_enter();
    const int displayed = rdisp_enter();
    const int followed = rdisp_follow_enter(displayed);
    const int others = rdisp_others_enter();
    const int shots = rshot_enter();
    const int foot = rfoot_enter();
    const int radar = rradar_enter();
    const int aimed = paimp_enter();
    mwatch_render();   /* diagnostic (native_gate_map_watch): the map camera's bank as drawn */
    dclk_frame_enter();   /* native_gate_display_clock: this frame's display time for the named draws */
    fxc_render();      /* diagnostic (native_gate_fx_clock): the clocks and effects a drawn frame sees */
    const int ring = scl_ring_enter();
    __try {
        if (split) {
            *word = start;
        }
        InterlockedExchange(&render_rng_in_slot, 1);
        pres_render_call(original, self);
        rfoot_frame();
    } __finally {
        DWORD error = GetLastError();
        InterlockedExchange(&render_rng_in_slot, 0);
        scl_ring_leave(ring);
        dclk_frame_leave();
        paimp_leave(aimed);
        rradar_leave(radar);
        rfoot_leave(foot);
        rshot_leave(shots);
        rdisp_others_leave(others);
        rdisp_follow_leave(followed);
        rdisp_leave(displayed);
        predict_present_leave(presented);
        after = *word;
        if (split) {
            render_rng_state = after;
            *word = caller;
        }
        render_rng_exit = *word;
        if (AbnormalTermination()) {
            InterlockedIncrement64(&render_rng_failures);
            render_rng_stage = "exception";
        }
        SetLastError(error);
    }
    QueryPerformanceCounter(&slot_end);
    rf_slot10_done(slot_end.QuadPart - slot_begin.QuadPart);
    uint64_t steps = render_rng_distance(start, after);
    if (steps == UINT64_MAX) {
        ++render_rng_unknown;
    } else {
        render_rng_steps += steps;
        render_rng_frame_steps += steps;
    }
    if (inserts) {
        uint64_t added = *inserts - ids;
        render_rng_ids += added;
        render_rng_frame_ids += added;
    }
    render_rng_stage = "done";
}
/* The map and the fullscreen menus in an extra frame, and the measurement of every call (ui_frames.h). */
static void uif_frame(volatile uint64_t *word);
static void render_rng_move(void *self) {
    render_rng_fn original = (render_rng_fn)(X4P(RENDER_RNG_MOVE));
    if (!InterlockedCompareExchange(&render_rng_active, 0, 0)) {
        original(self);
        return;
    }
    void **slots = *(void ***)((unsigned char *)NtCurrentTeb() + 0x58);
    unsigned char *tls = slots ? (unsigned char *)slots[0] : NULL;
    if (!tls || *(volatile uint32_t *)(tls + 0x314) != 1) {
        ++render_rng_foreign;
        original(self);
        return;
    }
    uif_frame((volatile uint64_t *)(tls + 0x318));
    unsigned char *map = *(unsigned char *volatile *)(X4P(RENDER_RNG_ID_MAP));
    render_rng_execute(original, self, (volatile uint64_t *)(tls + 0x318),
                       map ? (volatile uint64_t *)(map + 0x38) : NULL);
}

/* ---- Install, check, restore ---- */

static int render_rng_swap(void *expected, void *value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(RENDER_RNG_ENTRY), 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual =
            InterlockedCompareExchangePointer((void *volatile *)(X4P(RENDER_RNG_ENTRY)), value, expected);
    VirtualProtect(X4P(RENDER_RNG_ENTRY), 8, old, &ignored);
    return actual == expected;
}
static int render_rng_pins(void) {
    return hash_ok(X4P(RENDER_RNG_MOVE), 106,
                   "5d20ad384ae9ce74bb15625b923fd33638ad20d3f9e553c5d9cb7d264b20ed6f") &&
           hash_ok(X4P(RENDER_RNG_CLIENT), 174,
                   "faf61b940146abf385a9fb155bf180348fcfc7b7246cd52284fa227bfa2629b2") &&
           hash_ok(X4P(RENDER_RNG_CAMERA), 32,
                   "67aa70787d093d7f2511df0076d4e86a07c3adb0a846cfeb50568d75f504b55d") &&
           /* Random::FloatState: the step model above. */
           hash_ok(X4P(0x14ddc90), 0x78,
                   "584854a7bdbf956043c7756157888674152bd0ffc0a307c00f29537332e8780e") &&
           /* AutoIDMap InsertAtSlot: inc qword [r10+0x38]. */
           hash_ok(X4P(0xcc64d), 4, "7e104436070ef74ec041571d6ced9696c075c6783c63a65a92125a49fc548d74") &&
           /* VBI dispatch: slots 0..16 in index order. */
           hash_ok(X4P(0xef4681), 64, "161234434ac6f861075f55a3b7b5e4643a45c7b72045b225e4c6a3cdbc78cd6d");
}
/* The framediet DLL wraps this entry (rng_split) and the camera context
 * entries (camera); its skips would change what slot 10 draws and allocates. */
static int render_rng_foreign_patch(void) {
    return GetModuleHandleW(L"x4lan_framediet_64.dll") != NULL ||
           *(void *volatile *)(X4P(RENDER_RNG_CLIENT_ENTRY)) != (void *)(X4P(RENDER_RNG_CLIENT)) ||
           *(void *volatile *)(X4P(RENDER_RNG_CAMERA_ENTRY)) != (void *)(X4P(RENDER_RNG_CAMERA));
}
static int render_rng_arm(int mode) {
    if (render_rng_installed) {
        return stats.active && mode == render_rng_mode; /* Identical rerun after a loading-UI reload. */
    }
    if ((mode != RENDER_RNG_SPLIT && mode != RENDER_RNG_OBSERVE) || !stats.active ||
        (boot_mode && boot_phase) || stats.issued || GetCurrentThreadId() != ui_thread ||
        !render_rng_pins()) {
        return 0;
    }
    if (render_rng_foreign_patch()) {
        render_rng_stage = "foreign_patch";
        return 0;
    }
    render_rng_state = lockstep_seed(RENDER_RNG_DOMAIN, 0, 0, 0, 0, 0);
    render_rng_mode = mode;
    render_rng_calls = render_rng_steps = render_rng_unknown = render_rng_ids = render_rng_foreign = 0;
    render_rng_frame = UINT64_MAX;
    if (!render_rng_swap(X4P(RENDER_RNG_MOVE), (void *)render_rng_move)) {
        render_rng_stage = "entry";
        return 0;
    }
    render_rng_installed = 1;
    render_rng_stage = "armed";
    InterlockedExchange(&render_rng_active, 1);
    return 1;
}
/* Main-thread tick check; any failure stops the gate with reason 90. */
static int render_rng_check(void) {
    if (InterlockedCompareExchange64(&render_rng_failures, 0, 0)) {
        return 0;
    }
    const char *why = *(void *volatile *)(X4P(RENDER_RNG_ENTRY)) != (void *)render_rng_move ? "entry_changed"
                      : render_rng_foreign_patch()                                          ? "foreign_patch"
                                                                                            : NULL;
    if (why) {
        render_rng_stage = why;
        InterlockedIncrement64(&render_rng_failures);
        return 0;
    }
    return 1;
}
static void render_rng_restore(void) {
    InterlockedExchange(&render_rng_active, 0);
    if (!render_rng_installed) {
        return;
    }
    render_rng_restored =
            render_rng_swap((void *)render_rng_move, X4P(RENDER_RNG_MOVE)); /* a foreign value stays */
    if (render_rng_restored) {
        render_rng_installed = 0;
    }
}

/* ---- Status ---- */

static int render_rng_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "mode",
                render_rng_mode == RENDER_RNG_SPLIT     ? "split"
                : render_rng_mode == RENDER_RNG_OBSERVE ? "observe"
                                                        : "off");
    status_int(&row, "armed", render_rng_active);
    status_int(&row, "installed", render_rng_installed);
    status_u64(&row, "frame", render_rng_frame == UINT64_MAX ? 0 : render_rng_frame);
    status_u64(&row, "calls", render_rng_calls);
    status_u64(&row, "frame_calls", render_rng_frame_calls);
    status_u64(&row, "steps", render_rng_steps);
    status_u64(&row, "frame_steps", render_rng_frame_steps);
    status_u64(&row, "unknown", render_rng_unknown);
    status_u64(&row, "ids", render_rng_ids);
    status_u64(&row, "frame_ids", render_rng_frame_ids);
    status_u64(&row, "foreign", render_rng_foreign);
    status_hex64(&row, "entry", render_rng_entry);
    status_hex64(&row, "exit", render_rng_exit);
    status_hex64(&row, "render", render_rng_state);
    status_int(&row, "restored", render_rng_restored);
    status_text(&row, "stage", render_rng_stage);
    status_i64(&row, "failures", render_rng_failures);
    return status_end(&row);
}
