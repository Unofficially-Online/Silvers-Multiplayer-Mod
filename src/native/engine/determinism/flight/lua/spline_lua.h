/* Spline flight (Lua): gate.spline_join_all and gate.spline (determinism/flight/spline.h).
 * The probe (tools/dev/native_gate_probe.lua) calls them on the UI thread: the arming before the first
 * admitted frame, the SPLINE rows every traced tick. core/gate.c includes this file where these functions
 * stood in the unit.
 * History: docs/native/history/spline.md */

#ifndef X4MP_RUST_SPLINE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.spline_join_all(): every spline update waits for its published route; 1 armed. */
static int lua_spline_join_all(lua_State *L) {
    p_lua_pushnumber(L, spline_join_all_arm());
    return 1;
}

/* ---- Fixture rows (diagnostic) ---- */

/* gate.spline(actor): fixture ship actor's last spline update, the SPLINE row; nil when never installed. */
static int lua_spline(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    /* Captured arrays only: the last sample stays readable after the restore, so the failed tick shows. */
    if ((!spline_installed && !spline_restored) || GetCurrentThreadId() != ui_thread || !isfinite(actor) ||
        !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    spline_sample *s = &spline_samples[(unsigned)actor - 1];
    char out[8192];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_u64(&row, "cheap", s->cheap);
    status_u64(&row, "applied_cheap", s->applied_cheap);
    status_u64(&row, "player", s->player);
    status_hex_digits(&row, "dt", s->dt, 8);
    status_hex64(&row, "time", s->time);
    const uint32_t *blocks[] = {s->model[0], s->model[1], s->slot[0], s->slot[1], s->params};
    const unsigned counts[] = {0x4b0 / 4, 0x4b0 / 4, 0x1a0 / 4, 0x1a0 / 4, 0x1a0 / 4};
    const char *names[] = {"model_before", "model_after", "before", "after", "params"};
    status_u64(&row, "waited", s->waited);
    status_key(&row, "pending_before");
    status_append_u64(&row, s->pending_count[0]);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, s->pending_status[0], 8);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, s->pending_flags[0], 8);
    status_key(&row, "pending_after");
    status_append_u64(&row, s->pending_count[1]);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, s->pending_status[1], 8);
    status_append_text(&row, ":");
    status_append_hex_digits(&row, s->pending_flags[1], 8);
    for (unsigned block = 0; block < 5; block++) {
        status_key(&row, names[block]);
        for (unsigned i = 0; i < counts[block]; i++) {
            status_append_hex_digits(&row, blocks[block][i], 8);
        }
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/flight/spline/rust_check.h"
#endif
#else
#include "determinism/flight/spline/rust_lua.h"
#endif
