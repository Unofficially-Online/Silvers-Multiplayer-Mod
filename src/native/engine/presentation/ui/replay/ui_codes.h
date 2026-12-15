/* Keep menu previews out of the simulation's object codes. A ship's code seeds a job
 * quota draw. A preview on one client must not change the code of the next ship.
 * The outer UI move can draw local codes on either side of a shared probe frame.
 * The probe's own writes and the two hot-join writes stay canonical.
 * Turn on with native_gate_ui_codes, a session default with UI replay. */
#include "x4/ui/object_codes.h"

typedef struct {
    int on, pending, window, in_probe;
    uint32_t canon, probe_start;
    uint64_t moves, rewinds, rewound, kept, large;
    const char *why;
    volatile uint32_t *counter_test;
} uicode_state;

static uicode_state *uicode_current(void) {
    static uicode_state state = {.why = "-"};
    return &state;
}
#define uicode (*uicode_current())

static volatile uint32_t *uicode_counter(void) {
    return uicode.counter_test ? uicode.counter_test : x4_object_counter();
}
/* Codes drawn from a to b (the counter runs 1..2^24 and wraps to 1). */
static uint32_t uicode_drawn(uint32_t a, uint32_t b) {
    return (b - a) & UICODE_WRAP;
}
static int uicode_live(void) {
    return uicode.on && !uirep_stopped && GetCurrentThreadId() == ui_thread && !(boot_mode && boot_phase < 3);
}
static void uicode_snapshot(void) {
    uicode.canon = *uicode_counter();
    uicode.window = 1;
}
static void uicode_rewind(void) {
    if (!uicode.window) {
        return;
    }
    const uint32_t now = *uicode_counter();
    if (now == uicode.canon) {
        return;
    }
    const uint32_t drawn = uicode_drawn(uicode.canon, now);
    if (drawn > UICODE_LOCAL_MAX) {
        ++uicode.large;
        uicode.canon = now;
        return;
    }
    uicode.rewound += drawn;
    ++uicode.rewinds;
    *uicode_counter() = uicode.canon;
}
/* uirep_ui_move: the outermost UI move starts (the simulation ran before it: canonical) or
 * ends (its own draws go back). */
static void uicode_ui(int enter) {
    if (!uicode_live()) {
        uicode.window = 0;
        uicode.in_probe = 0;
        return;
    }
    if (enter) {
        ++uicode.moves;
        uicode.in_probe = 0;
        uicode_snapshot();
    } else {
        if (!uicode.in_probe) {
            uicode_rewind();
        }
        uicode.window = 0;
        uicode.in_probe = 0;
    }
}
/* gate.runtime_ids_probe: the probe's frame (applies, every client alike) starts (this
 * client's draws before it go back) or ends (what the applies drew is canonical). */
static void uicode_probe(int on) {
    if (!uicode_live() || !uicode.window) {
        return;
    }
    if (on) {
        uicode_rewind();
        uicode.in_probe = 1;
        uicode.probe_start = *uicode_counter();
    } else {
        if (uicode.in_probe) {
            uicode.kept += uicode_drawn(uicode.probe_start, *uicode_counter());
        }
        uicode.in_probe = 0;
        uicode_snapshot();
    }
}
/* A canonical write of the counter (the hot join's CODE admission and the resume's hold,
 * session/join/join_world.h): inside an open window the written value is the canonical one. */
static void uicode_canon_set(void) {
    if (uicode_live() && uicode.window) {
        uicode.canon = *uicode_counter();
    }
}
static void uicode_reset(void) {
    uicode.window = uicode.in_probe = 0;
    uicode.canon = uicode.probe_start = 0;
    uicode.moves = uicode.rewinds = uicode.rewound = uicode.kept = uicode.large = 0;
}
/* gate.ui_codes(1): on the frame thread, after gate.ui_replay. 1 armed (now, already, or
 * pending). The UI replay installs its wrappers at its first pass, after the probe's arm:
 * asked before that, the arm is pending (why=pending) and completes when the wrappers are in
 * (uirep_install -> uicode_installed); nothing is touched until then. X4's generator is
 * checked here. */
static int uicode_arm(void) {
    if (uicode.on || uicode.pending) {
        return 1;
    }
    if (!image) {
        uicode.why = "no_image";
        return 0;
    }
    if (GetCurrentThreadId() != ui_thread) {
        uicode.why = "thread";
        return 0;
    }
    if (!uicode_sites_ok()) {
        uicode.why = "sites";
        return 0;
    }
    uicode_reset();
    if (!uirep_installed) {
        uicode.pending = 1;
        uicode.why = "pending";
        return 1;
    }
    uicode.on = 1;
    uicode.why = "-";
    return 1;
}
static void uicode_installed(void) {
    if (!uicode.pending) {
        return;
    }
    uicode.pending = 0;
    uicode_reset();
    uicode.on = 1;
    uicode.why = "-";
}
static int uicode_status(char *out, size_t capacity) {
    const uint32_t counter = uicode.on && (uicode.counter_test || image) ? *uicode_counter() : 0u;
    const int n = snprintf(out, capacity,
                           "on=%d why=%s moves=%llu rewinds=%llu rewound=%llu kept=%llu"
                           " large=%llu counter=%u canon=%u",
                           uicode.on, uicode.why, (unsigned long long)uicode.moves,
                           (unsigned long long)uicode.rewinds, (unsigned long long)uicode.rewound,
                           (unsigned long long)uicode.kept, (unsigned long long)uicode.large, counter,
                           uicode.canon);
    return n > 0 && (size_t)n < capacity ? n : 0;
}
