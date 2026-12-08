/* UI frames: the map and the fullscreen menus move in every drawn frame, between the steps too.
 * The render-only and midstep frames run only X4's render, so the map's camera, its drag and zoom and every
 * menu stood still between two steps.
 * In such a frame the map's own Move runs to the frame's display time and the UI's slot runs once more.
 * Turn on: native_gate_ui_frames (on in every session; needs native_gate_render_fps); 'observe' measures.
 * Limits: clicks and keys still arrive at the next step; off on a parked host; stop 244 on a nested pass.
 * History: docs/native/history/ui_frames.md */

/* How it works.
 * In an extra frame, at the entry of slot 10's wrapper on the MoveWorker, with the thread's word on the
 * render stream: (1) every map camera's holomap is moved to the frame's display time in this client's view
 * scope, and its view bank refilled into the read bank this frame draws; (2) with a fullscreen menu shown,
 * slot 6 runs as a step runs it, with uif_extra set; in a midstep only when it fits the step's time budget.
 * Slots 3 and 4 never run. */

/* Entry points (callers in core/gate.c unless named; the Lua surface is presentation/ui/lua/ui_frames_lua.h).
 *   uif_configure(mode, started)   gate.ui_frames: before the start
 *   uif_frame(word)                presentation/render/render_rng.h: every slot 10 call on the frame thread
 *   uif_step_note()                path_release's end: every admitted step (slot 3 starts)
 *   uif_restore()                  at the stop
 *   uif_status(out, capacity)      the UI_FRAMES row; it also resets the status window
 *   uif_extra                      gate.ui_frames_extra: the probe skips its per-step frame
 *   uif_ui_object()                presentation/ui/hud_boxes.h: slot 6's object */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_ui_frames   true (default) | 'observe': the measurement only. A nested pass: stop 244. */

/* ---- X4's facts ---- */

#define UIF_STOP_REASON 244u
/* is any fullscreen menu displayed (a leaf: the menus' tree at 0x2f611c0, +0x40) */
#define UIF_MENU_SHOWN 0x8cd710u
#define UIF_MENU_SHOWN_SIZE 0x6au
#define UIF_MENU_SHOWN_SHA "16fc44abcc941c971102c8a4ca5d4a36025f763a099bcf3071bd26d27b19a1da"
#define UIF_HOLOMAP_MOVE 0xe18f30u /* U::HoloMap slot 674 (its Move) */
#define UIF_HOLOMAP_MOVE_SIZE 0x23fu
#define UIF_HOLOMAP_MOVE_SHA "7503a0910b75c84aa18b85fb49257e8a212805205b6907050a90e95c21492fc3"
#define UIF_REFILL 0x9799f0u /* a camera's view bank refill (camera, bank block) */
#define UIF_REFILL_SIZE 0x2e6u
#define UIF_REFILL_SHA "5f15d5c3f7ab81f3f044910eade398bf4aec1a6acd019490797f985bcb1fd46f"
#define UIF_HOLOMAP_VT 0x2c2cee0u /* U::HoloMap */
#define UIF_HOLOMAP_SLOT 674u
#define UIF_MAP_CONTROLLER_VT 0x2c3fba0u /* U::HoloMapCameraMovementController */
#define UIF_UI_VT 0x2bc07d0u /* UI::CUIController's XVbiHandler vtable (g_VbiTable[6] = CUIController+8) */
#define UIF_UI_SLOT 6u
#define UIF_CONTROLLER 0x20u /* camera+0x20: its movement controller */
#define UIF_HOLOMAP 0x90u /* controller+0x90: the holomap */
#define UIF_BEHAVIOR 0x2c0u /* holomap+0x2c0: its behaviour (the Move does nothing without one) */
#define UIF_LAST 0x2c8u /* holomap+0x2c8: the real time its Move last ran at (double) */
#define UIF_UNIVERSE 0x3d198f8u
#define UIF_CAMERAS 0x2c0u /* Universe+0x2c0: the cameras (inline pointers), count +0x3c0 */
#define UIF_CAMERA_COUNT 0x3c0u
#define UIF_CAMERAS_MAX 32u
#define UIF_BANK 0x30u /* camera+0x30+bank*0x2b0: its view bank */
#define UIF_BANK_STRIDE 0x2b0u
/* the entries: inline while the capacity (+0x290) is 8, else +0x10 holds them */
#define UIF_BANK_ENTRIES 0x10u
#define UIF_BANK_CAPACITY 0x290u
#define UIF_BANK_COUNT 0x2a0u
#define UIF_BANK_INLINE 8u
#define UIF_ENTRY 0x50u /* an entry: key, pad, translation row, three rotation rows */
#define UIF_VIEW_INDEX 0x38f4ee0u /* the MoveWorker's read bank */
#define UIF_DT_MIN 1e-4 /* the holomap's own floor: a smaller step does nothing */
#define UIF_DT_MAX 0.5 /* more than half a second to catch up (a pause, the first frame): the step's own */
#define UIF_IMAGE_SIZE 0x6fa9000u
#define UIF_UI_MARGIN_US 1000u /* the budget's margin for a UI pass in a midstep */
enum {
    UIF_OFF,
    UIF_ON,
    UIF_OBSERVE
};
enum {
    UIF_STEP,
    UIF_RENDER,
    UIF_MID,
    UIF_KINDS
};
typedef unsigned char (*uif_menu_fn)(void);
typedef void (*uif_obj_fn)(void *);
typedef uint64_t (*uif_refill_fn)(void *, void *);
/* X4's functions (resolved at the first frame; the tests put their own in). */
static struct {
    uif_menu_fn menu_shown;
    uif_obj_fn holomap_move;
    uif_refill_fn refill;
} uif_fn;

/* ---- State ---- */

/* The configuration (before the start) and the pass's state and counters (frame thread). */
static int uif_mode, uif_pins_checked, uif_map_off;
static volatile LONG uif_extra; /* inside an extra frame's UI pass (gate.ui_frames_extra) */
static const char *uif_stage = "off", *uif_why = "-";
static char uif_why_text[48];
static uint64_t uif_frames, uif_passes, uif_skip_menu, uif_skip_join, uif_skip_ui, uif_skip_state,
        uif_ui_calls, uif_ui_us_sum, uif_ui_us_max;
static uint64_t uif_skip_budget, uif_ui_est_us, uif_mid_ui, uif_render_ui;
static uint64_t uif_maps, uif_map_skips, uif_refills, uif_map_faults, uif_map_us_sum, uif_rng_steps,
        uif_rng_unknown, uif_menu_steps, uif_nested;
/* The measurement, per frame kind and per status window (frame thread; uif_status resets the window). */
static uint64_t uif_map_frames[UIF_KINDS], uif_map_moved[UIF_KINDS], uif_age_sum_us[UIF_KINDS],
        uif_age_max_us[UIF_KINDS];
static uint64_t uif_win_frames, uif_win_moved, uif_win_ui, uif_win_age_sum_us;
static int64_t uif_win_start, uif_step_at, uif_map_at;
static double uif_s_last;
static unsigned char *uif_seen_camera;
static unsigned char uif_seen_entry[UIF_ENTRY];
static int uif_seen_valid;

/* ---- Pins and configuration ---- */

static int uif_fail(const char *why) {
    if (!strcmp(uif_why, "-")) {
        uif_why = why;
    }
    uif_stage = "failed";
    return 0;
}
static uint32_t uif_vt(const unsigned char *object) {
    uintptr_t vt = 0;
    if (!object || !image || !sample_read(object, &vt, 8) || vt < (uintptr_t)image ||
        X4R(vt) >= UIF_IMAGE_SIZE) {
        return 0;
    }
    return (uint32_t)(X4R(vt));
}
static int uif_pins(void) {
    if (!uif_pins_checked) {
        void *slot = NULL;
        int ok = image && hash_ok(X4P(UIF_MENU_SHOWN), UIF_MENU_SHOWN_SIZE, UIF_MENU_SHOWN_SHA) &&
                 hash_ok(X4P(UIF_HOLOMAP_MOVE), UIF_HOLOMAP_MOVE_SIZE, UIF_HOLOMAP_MOVE_SHA) &&
                 hash_ok(X4P(UIF_REFILL), UIF_REFILL_SIZE, UIF_REFILL_SHA) &&
                 sample_read(X4P(UIF_HOLOMAP_VT) + 8u * UIF_HOLOMAP_SLOT, &slot, 8) &&
                 slot == (void *)(X4P(UIF_HOLOMAP_MOVE));
        if (ok && !uif_fn.menu_shown) {
            uif_fn.menu_shown = (uif_menu_fn)(void *)(X4P(UIF_MENU_SHOWN));
            uif_fn.holomap_move = (uif_obj_fn)(void *)(X4P(UIF_HOLOMAP_MOVE));
            uif_fn.refill = (uif_refill_fn)(void *)(X4P(UIF_REFILL));
        }
        uif_pins_checked = ok ? 1 : -1;
        if (!ok) {
            uif_fail("pins");
        }
    }
    return uif_pins_checked == 1;
}
/* gate.ui_frames(mode): before the start, with the render-only frames; afterwards the same value only. */
static int uif_configure(int mode, int started) {
    if (mode != UIF_OFF && mode != UIF_ON && mode != UIF_OBSERVE) {
        return 0;
    }
    if (started) {
        return uif_mode == mode;
    }
    if (mode && !rf_fps) {
        return 0;
    }
    uif_mode = mode;
    uif_stage = mode == UIF_ON ? "armed" : mode == UIF_OBSERVE ? "observe" : "off";
    uif_why = "-";
    uif_pins_checked = uif_map_off = 0;
    return 1;
}

/* ---- Pure rules ---- */

/* Pure: the holomap's Move brought to the frame's display time. last: the time it was last brought to; real:
 * X4's real time now; base: the real time of the step the frame follows; s: the frame's display offset; step:
 * one step. 1: *before goes into the holomap for X4's Move (whose step is then the frame's share), *after
 * afterwards, so the next Move counts from the frame's time. 0: nothing to do, or the step's own to do. */
static int uif_virtual(double last, double real, double base, double s, double step, double *before,
                       double *after) {
    if (!(step > 0) || !isfinite(last) || !isfinite(real) || !isfinite(base) || !isfinite(s)) {
        return 0;
    }
    if (s < 0) {
        s = 0;
    }
    if (s > 1) {
        s = 1;
    }
    const double target = base + s * step, dt = target - last;
    if (!(dt >= UIF_DT_MIN) || dt > UIF_DT_MAX) {
        return 0;
    }
    *before = real - dt;
    *after = target;
    return 1;
}
/* Pure: a UI pass fits this midstep: the last step's busy time, the midstep's slot 10, the pass's estimated
 * cost and the margin inside one tick, and the steps not behind. No tick: 1; no estimate yet: its first pass.
 */
static int uif_ui_fits(uint64_t busy_us, uint64_t mid_us, uint64_t ui_us, uint64_t tick_us,
                       uint64_t window_mean_us) {
    if (!tick_us) {
        return 1;
    }
    if (window_mean_us && window_mean_us * (100 - RMID_BEHIND_PCT) > tick_us * 100) {
        return 0;
    }
    return busy_us + mid_us + ui_us + UIF_UI_MARGIN_US <= tick_us;
}

/* ---- The map ---- */

/* The listed cameras that show a holomap (the map's and every menu's own; the radar's controller is another
 * class). */
static unsigned uif_map_cameras(unsigned char **cameras, unsigned char **holomaps, unsigned capacity) {
    unsigned char *universe = NULL;
    uint64_t count = 0;
    unsigned n = 0;
    if (!image || !sample_read(X4P(UIF_UNIVERSE), &universe, 8) || !universe ||
        !sample_read(universe + UIF_CAMERA_COUNT, &count, 8)) {
        return 0;
    }
    if (count > UIF_CAMERAS_MAX) {
        count = UIF_CAMERAS_MAX;
    }
    for (uint64_t i = 0; i < count && n < capacity; i++) {
        unsigned char *camera = NULL, *controller = NULL, *holomap = NULL, *behavior = NULL;
        if (!sample_read(universe + UIF_CAMERAS + 8u * i, &camera, 8) || !camera ||
            !sample_read(camera + UIF_CONTROLLER, &controller, 8) ||
            uif_vt(controller) != UIF_MAP_CONTROLLER_VT ||
            !sample_read(controller + UIF_HOLOMAP, &holomap, 8) || uif_vt(holomap) != UIF_HOLOMAP_VT ||
            !sample_read(holomap + UIF_BEHAVIOR, &behavior, 8) || !behavior) {
            continue;
        }
        cameras[n] = camera;
        holomaps[n] = holomap;
        ++n;
    }
    return n;
}
static unsigned uif_read_bank(void) {
    unsigned bank = 2;
    return image && sample_read(X4P(UIF_VIEW_INDEX), &bank, 4) && bank <= 1 ? bank : 2;
}
/* The frame's display offset: the midstep's, or the render-only frames' 'gap' clock
 * (presentation/render/render_display.h). */
static double uif_offset(int midstep) {
    return midstep ? rmid_s : rdisp_time_offset();
}
/* The map part of a pass: every map camera's holomap to the frame's time, its bank refilled into the read
 * bank. */
static void uif_maps_pass(int midstep, unsigned bank) {
    unsigned char *cameras[UIF_CAMERAS_MAX], *holomaps[UIF_CAMERAS_MAX];
    const unsigned n = uif_map_cameras(cameras, holomaps, UIF_CAMERAS_MAX);
    if (!n || uif_map_off || bank > 1 || !gate_tick_hz) {
        return;
    }
    const double step = 1.0 / (double)gate_tick_hz, s = uif_offset(midstep);
    double real = 0;
    memcpy(&real, X4P(REAL_RVA), 8);
    const double base = midstep ? real - step : real;
    const int64_t t0 = rf_qpc();
    uif_s_last = s;
    const DWORD scope = rid_scope_thread;
    rid_scope(1);
    __try { /* the view scope back also when an exception of X4's unwinds through here */
        for (unsigned i = 0; i < n && !uif_map_off; i++) {
            int done = 0;
            for (unsigned j = 0; j < i; j++) {
                if (holomaps[j] == holomaps[i]) {
                    done = 1; /* one holomap, two cameras: one Move */
                }
            }
            if (!done) {
                double last = 0, before = 0, after = 0;
                if (!sample_read(holomaps[i] + UIF_LAST, &last, 8) ||
                    !uif_virtual(last, real, base, s, step, &before, &after)) {
                    ++uif_map_skips;
                } else {
                    int fault = 0;
                    __try {
                        memcpy(holomaps[i] + UIF_LAST, &before, 8);
                        uif_fn.holomap_move(holomaps[i]);
                        memcpy(holomaps[i] + UIF_LAST, &after, 8);
                    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION
                                        ? EXCEPTION_EXECUTE_HANDLER
                                        : EXCEPTION_CONTINUE_SEARCH) {
                        fault = 1;
                    }
                    if (fault) {
                        ++uif_map_faults;
                        uif_map_off = 1;
                        if (!strcmp(uif_why, "-")) {
                            snprintf(uif_why_text, sizeof(uif_why_text), "map_fault");
                            uif_why = uif_why_text;
                        }
                        break;
                    }
                    ++uif_maps;
                }
            }
            int fault = 0;
            __try {
                uif_fn.refill(cameras[i], cameras[i] + UIF_BANK + (size_t)bank * UIF_BANK_STRIDE);
            } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                         : EXCEPTION_CONTINUE_SEARCH) {
                fault = 1;
            }
            if (fault) {
                ++uif_map_faults;
                uif_map_off = 1;
                if (!strcmp(uif_why, "-")) {
                    uif_why = "refill_fault";
                }
                break;
            }
            ++uif_refills;
            uif_map_at = rf_qpc();
        }
    } __finally {
        rid_scope_thread = scope;
    }
    uif_map_us_sum += rf_us(rf_qpc() - t0);
}

/* ---- The UI ---- */

/* Slot 6's object: the table's entry (a render-only frame masked it: the saved one), CUIController+8 with its
 * vtable. */
static void *uif_ui_object(void) {
    unsigned char *table = NULL;
    void *object = NULL;
    if (!image || !sample_read(X4P(TABLE_RVA), &table, 8) || !table) {
        return NULL;
    }
    if (rf_masked && rf_table == table && rf_saved[UIF_UI_SLOT]) {
        object = rf_saved[UIF_UI_SLOT];
    } else if (!sample_read(table + 8u * UIF_UI_SLOT, &object, 8)) {
        return NULL;
    }
    return object && uif_vt(object) == UIF_UI_VT ? object : NULL;
}
/* The UI part of a pass: slot 6 as the step runs it, the probe told it is an extra frame. */
static void uif_ui_pass(void *object) {
    void (*move)(void *) = NULL;
    if (!sample_read(*(unsigned char **)object + 8, &move, 8) || !move) {
        ++uif_skip_ui;
        return;
    }
    const int64_t t0 = rf_qpc();
    InterlockedExchange(&uif_extra, 1);
    __try {
        move(object);
    } __finally {
        InterlockedExchange(&uif_extra, 0);
    }
    const uint64_t us = rf_us(rf_qpc() - t0);
    ++uif_ui_calls;
    ++uif_win_ui;
    uif_ui_us_sum += us;
    if (us > uif_ui_us_max) {
        uif_ui_us_max = us;
    }
    uif_ui_est_us = uif_ui_est_us ? (7 * uif_ui_est_us + us) / 8 : us;
}

/* ---- Measurement ---- */

/* The measurement of every slot 10 call: the first map camera's drawn entry against the last one, the
 * picture's age. */
static void uif_measure(int kind, unsigned bank) {
    unsigned char *cameras[1], *holomaps[1];
    if (bank > 1 || !uif_map_cameras(cameras, holomaps, 1)) {
        uif_seen_valid = 0;
        return;
    }
    unsigned char *block = cameras[0] + UIF_BANK + (size_t)bank * UIF_BANK_STRIDE,
                  *entries = block + UIF_BANK_ENTRIES, entry[UIF_ENTRY];
    uint64_t capacity = 0, count = 0;
    if (!sample_read(block + UIF_BANK_CAPACITY, &capacity, 8) ||
        !sample_read(block + UIF_BANK_COUNT, &count, 8) || !count) {
        uif_seen_valid = 0;
        return;
    }
    if (capacity != UIF_BANK_INLINE && !sample_read(block + UIF_BANK_ENTRIES, &entries, 8)) {
        uif_seen_valid = 0;
        return;
    }
    if (!sample_read(entries, entry, UIF_ENTRY)) {
        uif_seen_valid = 0;
        return;
    }
    const int moved =
            uif_seen_valid && uif_seen_camera == cameras[0] && memcmp(entry, uif_seen_entry, UIF_ENTRY);
    memcpy(uif_seen_entry, entry, UIF_ENTRY);
    uif_seen_camera = cameras[0];
    uif_seen_valid = 1;
    const int64_t now = rf_qpc();
    const uint64_t age = uif_map_at && now > uif_map_at ? rf_us(now - uif_map_at) : 0;
    ++uif_map_frames[kind];
    uif_age_sum_us[kind] += age;
    if (age > uif_age_max_us[kind]) {
        uif_age_max_us[kind] = age;
    }
    ++uif_win_frames;
    uif_win_age_sum_us += age;
    if (moved) {
        ++uif_map_moved[kind];
        ++uif_win_moved;
    }
}
/* path_release's end (MoveWorker, every admitted step): slot 3 starts, the step's own map update with it. */
static void uif_step_note(void) {
    if (uif_mode) {
        uif_step_at = rf_qpc();
    }
}

/* ---- One frame ---- */

/* Every slot 10 call on the MoveWorker, before the render wrapper: the pass in an extra frame, then the
 * measurement. word: the thread's RNG word. */
static void uif_frame(volatile uint64_t *word) {
    if (!uif_mode || !stats.active || boot_phase != 3 || GetCurrentThreadId() != ui_thread) {
        return;
    }
    if (!uif_win_start) {
        uif_win_start = rf_qpc();
    }
    const int extra = InterlockedCompareExchange(&rf_frame_open, 0, 0) != 0,
              midstep = extra && InterlockedCompareExchange(&rmid_open, 0, 0) != 0;
    const int kind = midstep ? UIF_MID : extra ? UIF_RENDER : UIF_STEP;
    if (!uif_pins()) {
        return;
    }
    const unsigned bank = uif_read_bank();
    if (kind == UIF_STEP) {
        uif_map_at = uif_step_at;
        if (uif_fn.menu_shown()) {
            ++uif_menu_steps;
            ++uif_win_ui;
        }
    } else if (uif_mode == UIF_ON) {
        ++uif_frames;
        if (InterlockedCompareExchange(&uif_extra, 0, 0)) {
            ++uif_nested;
            uif_fail("nested");
            finish(UIF_STOP_REASON);
            return;
        }
        unsigned char *cameras[1], *holomaps[1];
        const int menu = uif_fn.menu_shown() != 0, maps = uif_map_cameras(cameras, holomaps, 1) != 0;
        if (join_catching_up()) {
            ++uif_skip_join;
        } else if (!menu && !maps) {
            ++uif_skip_menu;
        } else if (bank > 1) {
            ++uif_skip_state;
        } else {
            const int split = render_rng_mode == RENDER_RNG_SPLIT;
            const uint64_t caller = *word, start = split ? render_rng_state : caller;
            volatile uint64_t after = start;
            __try {
                if (split) {
                    *word = start;
                }
                uif_maps_pass(midstep, bank);
                /* the UI only with a fullscreen menu (a HUD map never runs it); in a midstep only within the
                 * step's budget */
                const uint64_t tick_us = gate_tick_hz ? 1000000u / gate_tick_hz : 0;
                const int fits =
                        !midstep ||
                        uif_ui_fits((uint64_t)InterlockedCompareExchange64(&rmid_busy_us, 0, 0),
                                    rf_slot10_r_us, uif_ui_est_us, tick_us,
                                    (uint64_t)InterlockedCompareExchange64(&rmid_window_mean_us, 0, 0));
                void *object = menu && fits ? uif_ui_object() : NULL;
                if (object) {
                    uif_ui_pass(object);
                    if (midstep) {
                        ++uif_mid_ui;
                    } else {
                        ++uif_render_ui;
                    }
                } else if (menu && !fits) {
                    ++uif_skip_budget;
                } else if (menu) {
                    ++uif_skip_ui;
                }
            } __finally {
                after = *word;
                if (split) {
                    render_rng_state = after;
                    *word = caller;
                }
            }
            const uint64_t steps = render_rng_distance(start, after);
            if (steps == UINT64_MAX) {
                ++uif_rng_unknown;
            } else {
                uif_rng_steps += steps;
            }
            ++uif_passes;
            uif_stage = "running";
        }
    }
    uif_measure(kind, bank);
}

/* ---- Stop and status ---- */

/* The session's end: nothing of ours is in place outside a pass (its own __finally ends it). */
static void uif_restore(void) {
    if (uif_mode && strcmp(uif_stage, "failed")) {
        uif_stage = "stopped";
    }
}
/* uif_status's fields mode= to map= */
static void uif_status_mode(status_row *row) {
    status_text(row, "mode", uif_mode == UIF_ON ? "on" : uif_mode == UIF_OBSERVE ? "observe" : "off");
    status_text(row, "stage", uif_stage);
    status_text(row, "why", uif_why);
    status_u64(row, "frames", uif_frames);
    status_u64(row, "passes", uif_passes);
    status_key(row, "skips");
    status_append_text(row, "menu:");
    status_append_u64(row, uif_skip_menu);
    status_append_text(row, "/join:");
    status_append_u64(row, uif_skip_join);
    status_append_text(row, "/ui:");
    status_append_u64(row, uif_skip_ui);
    status_append_text(row, "/state:");
    status_append_u64(row, uif_skip_state);
    status_append_text(row, "/budget:");
    status_append_u64(row, uif_skip_budget);
    status_u64(row, "ui_calls", uif_ui_calls);
    status_u64(row, "ui_mean_us", uif_ui_calls ? uif_ui_us_sum / uif_ui_calls : 0);
    status_u64(row, "ui_max_us", uif_ui_us_max);
    status_u64(row, "ui_est_us", uif_ui_est_us);
    status_u64(row, "ui_mid", uif_mid_ui);
    status_u64(row, "ui_render", uif_render_ui);
    status_u64(row, "maps", uif_maps);
    status_u64(row, "map_skips", uif_map_skips);
    status_u64(row, "refills", uif_refills);
    status_u64(row, "map_faults", uif_map_faults);
    status_int(row, "map_off", uif_map_off);
    status_u64(row, "map_mean_us", uif_passes ? uif_map_us_sum / uif_passes : 0);
    status_u64(row, "rng_steps", uif_rng_steps);
    status_u64(row, "rng_unknown", uif_rng_unknown);
    status_u64(row, "menu_steps", uif_menu_steps);
    status_u64(row, "nested", uif_nested);
    status_i64(row, "s_last_x1000", uif_s_last * 1000.0);
    status_key(row, "map");
    status_append_u64(row, uif_map_frames[0]);
    status_append_text(row, "/");
    status_append_u64(row, uif_map_frames[1]);
    status_append_text(row, "/");
    status_append_u64(row, uif_map_frames[2]);
}
static int uif_status(char *out, size_t capacity) {
    const int64_t now = rf_qpc(), span = uif_win_start && now > uif_win_start ? now - uif_win_start : 0;
    const uint64_t span_us = rf_us(span);
    const uint64_t map_fps_x10 = span_us ? uif_win_moved * 10000000ull / span_us : 0,
                   ui_fps_x10 = span_us ? uif_win_ui * 10000000ull / span_us : 0;
    const uint64_t win_age = uif_win_frames ? uif_win_age_sum_us / uif_win_frames : 0;
    status_row row = status_begin(out, capacity);
    uif_status_mode(&row);
    status_key(&row, "moved");
    status_append_u64(&row, uif_map_moved[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, uif_map_moved[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, uif_map_moved[2]);
    status_key(&row, "age_us");
    status_append_u64(&row, uif_map_frames[0] ? uif_age_sum_us[0] / uif_map_frames[0] : 0);
    status_append_text(&row, "/");
    status_append_u64(&row, uif_map_frames[1] ? uif_age_sum_us[1] / uif_map_frames[1] : 0);
    status_append_text(&row, "/");
    status_append_u64(&row, uif_map_frames[2] ? uif_age_sum_us[2] / uif_map_frames[2] : 0);
    status_key(&row, "age_max_us");
    status_append_u64(&row, uif_age_max_us[0]);
    status_append_text(&row, "/");
    status_append_u64(&row, uif_age_max_us[1]);
    status_append_text(&row, "/");
    status_append_u64(&row, uif_age_max_us[2]);
    status_u64(&row, "win_ms", span_us / 1000);
    status_u64(&row, "win_frames", uif_win_frames);
    status_u64(&row, "win_moved", uif_win_moved);
    status_u64(&row, "win_ui", uif_win_ui);
    status_u64(&row, "win_age_us", win_age);
    status_u64(&row, "map_fps_x10", map_fps_x10);
    status_u64(&row, "ui_fps_x10", ui_fps_x10);
    uif_win_frames = uif_win_moved = uif_win_ui = uif_win_age_sum_us = 0;
    uif_win_start = now;
    return status_end(&row);
}
