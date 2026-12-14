/* Mode tint: the cockpit tint of a player 2..N's own travel drive, long-range scan or scan mode.
 * X4 tints the cockpit from mode scripts that hear player 1 only, so players 2..N got the sound but no tint.
 * gate.mode_tint(activity) sets X4's tint globals as its own action does, on this client's screen only.
 * Turn on: no own switch; the UI replay calls it when this client's mode changes (native_gate_ui_replay).
 * Limits: steady colour, without X4's pulse while the travel drive charges; nothing reaches the simulation.
 * History: docs/native/history/mode_tint.md */

#ifndef X4MP_RUST_MODE_TINT /* the C module; Rust: src/native/rust/engine */
/* Entry points (callers in core/gate.c; the Lua surface is presentation/ui/lua/mode_tint_lua.h).
 *   mtint_apply(activity)       gate.mode_tint: the UI replay's mode sounds, when this client's own slot's
 *                               mode changes (UI thread); 1..3 a mode's colour, 0 X4's reset
 *   mtint_look(out, capacity)   gate.mode_tint_look: the tint as the cockpit reads it, for tests */

#include "presentation/ui/mode_tint/types.h" /* the X4 code and data, the count of modes */

/* ---- The mode colours ---- */

/* Each mode's colour as X4 9.00's libraries/colors.xml has it (ARGB), before the colour-blind transform. */
static const uint32_t mtint_argb[MTINT_MODES] = {0u, 0xffb36100u, 0xff4dfcffu,
                                                 0xffb300b3u}; /* none, travel, long-range scan, scan */

/* ---- State (UI thread) ---- */

static int mtint_checked, mtint_ok; /* the pins checked once, and their answer; ok drops at a fault */
static int mtint_last = -1;         /* the last mode applied */
static volatile LONG64 mtint_sets, mtint_resets, mtint_refused;
static const char *mtint_why = "-";      /* why the last call refused, or "-" */
static int (*mtint_own_slot_test)(void); /* tests: this client's own slot */

/* ---- Pins ---- */

/* 1 when X4's tint action and its colour transform are the pinned ones; checked once. */
static int mtint_pins(void) {
    if (!mtint_checked) {
        mtint_checked = 1;
        mtint_ok = image && hash_ok(X4P(MTINT_ACTION), MTINT_ACTION_SIZE, MTINT_ACTION_SHA) &&
                   hash_ok(X4P(MTINT_TRANSFORM), MTINT_TRANSFORM_SIZE, MTINT_TRANSFORM_SHA);
        if (!mtint_ok) {
            mtint_why = "pins";
        }
    }
    return mtint_ok;
}

/* ---- Set and reset ---- */

/* The HUD's colour object; NULL when there is none. */
static void *mtint_hud(void) {
    unsigned char *ui = NULL, *cell = NULL;
    void *hud = NULL;
    if (!read_local(X4P(MTINT_UI), &ui, 8) || !ui || !read_local(ui + MTINT_UI_HUD, &cell, 8) || !cell ||
        !read_local(cell, &hud, 8)) {
        return NULL;
    }
    return hud;
}
/* 1 done. The mode's colour (1..3) or X4's reset (0); this client's own slot only, the frame thread only. */
static int mtint_apply(int activity) {
    const int own = mtint_own_slot_test ? mtint_own_slot_test() : (int)stats.slot;
    if (activity < 0 || activity >= (int)MTINT_MODES || own < 2 || own > (int)PILOT_SLOTS ||
        GetCurrentThreadId() != ui_thread) {
        InterlockedIncrement64(&mtint_refused);
        mtint_why = "refused";
        return 0;
    }
    if (!mtint_pins()) {
        InterlockedIncrement64(&mtint_refused);
        return 0;
    }
    void *hud = mtint_hud();
    __try {
        if (!activity) { /* as X4's set_cockpit_tint resettodefault sethudcolors */
            const float zero[4] = {0, 0, 0, 0};
            const double none = -1.0;
            const float f0 = 0.0f;
            memcpy(X4P(MTINT_COLOUR), zero, 16);
            memcpy(X4P(MTINT_FREQUENCY), &f0, 4);
            memcpy(X4P(MTINT_END_FREQUENCY), &f0, 4);
            memcpy(X4P(MTINT_AMPLITUDE), &f0, 4);
            memcpy(X4P(MTINT_DURATION), &none, 8);
            if (hud) {
                ((void (*)(void *))(*(void ***)hud)[MTINT_HUD_RESET / 8])(hud);
            }
            InterlockedIncrement64(&mtint_resets);
        } else { /* as X4's set_cockpit_tint with a colour: steady, no pulse, no duration */
            uint32_t argb = mtint_argb[activity];
            void *map = NULL;
            if (read_local(X4P(MTINT_COLOURS), &map, 8) && map) {
                ((void (*)(void *, uint32_t *))(void *)X4P(MTINT_TRANSFORM))(map, &argb);
            }
            const float scale = 1.0f / 255.0f;
            const float colour[4] = {(float)((argb >> 16) & 0xffu) * scale,
                                     (float)((argb >> 8) & 0xffu) * scale, (float)(argb & 0xffu) * scale,
                                     0.0f};
            const double none = -1.0;
            const float f0 = 0.0f;
            memcpy(X4P(MTINT_COLOUR), colour, 16);
            memcpy(X4P(MTINT_FREQUENCY), &f0, 4);
            memcpy(X4P(MTINT_END_FREQUENCY), &f0, 4);
            memcpy(X4P(MTINT_AMPLITUDE), &f0, 4);
            memcpy(X4P(MTINT_DURATION), &none, 8);
            InterlockedIncrement64(&mtint_sets);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        mtint_ok = 0;
        mtint_why = "fault";
        InterlockedIncrement64(&mtint_refused);
        return 0;
    }
    mtint_last = activity;
    mtint_why = "-";
    return 1;
}

/* ---- Look ---- */

/* The tint as the cockpit reads it: colour, frequency, amplitude, duration; then this module's counts. */
static int mtint_look(char *out, size_t capacity) {
    float colour[4] = {0, 0, 0, 0}, frequency = 0, amplitude = 0;
    double duration = 0;
    if (image) {
        read_local(X4P(MTINT_COLOUR), colour, 16);
        read_local(X4P(MTINT_FREQUENCY), &frequency, 4);
        read_local(X4P(MTINT_AMPLITUDE), &amplitude, 4);
        read_local(X4P(MTINT_DURATION), &duration, 8);
    }
    const int tinted = colour[0] != 0.0f || colour[1] != 0.0f || colour[2] != 0.0f;
    status_row row = status_begin(out, capacity);
    status_int(&row, "tint", tinted);
    status_key(&row, "rgb");
    status_append_fixed(&row, colour[0], 3);
    status_append_text(&row, "/");
    status_append_fixed(&row, colour[1], 3);
    status_append_text(&row, "/");
    status_append_fixed(&row, colour[2], 3);
    status_fixed(&row, "frequency", frequency, 2);
    status_fixed(&row, "amplitude", amplitude, 2);
    status_fixed(&row, "duration", duration, 2);
    status_key(&row, "own_tint");
    status_append_int(&row, mtint_ok);
    status_append_text(&row, "/");
    status_append_i64(&row, mtint_sets);
    status_append_text(&row, "/");
    status_append_i64(&row, mtint_resets);
    status_append_text(&row, "/");
    status_append_i64(&row, mtint_refused);
    status_int(&row, "last", mtint_last);
    status_text(&row, "why", mtint_why);
    return status_end(&row);
}
#else
#include "presentation/ui/mode_tint/rust.h"
#endif
