/* Velocity trace, Lua surface: gate.velocity(ship, n) is the VELOCITY row of the ship's n-th call this tick,
 * gate.velocity(ship, 0) their count.
 * Turn on: native_gate_velocity_diag (VELOCITY rows at the trace ticks).
 * Module: diagnostics/traces/velocity.h. History: docs/native/history/velocity.md */

#ifndef X4MP_RUST_VELOCITY /* the C Lua methods; Rust: rust_lua.h */
/* ---- Rows ---- */

static int lua_velocity(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), ordinal = p_lua_tonumber(L, 2);
    if (!velocity_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) ||
        ordinal < 0 || ordinal > VELOCITY_MAX || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    velocity_trace *trace = &velocity_traces[(unsigned)actor - 1];
    unsigned count = trace->tick == stats.issued ? trace->count : 0;
    if (ordinal == 0) {
        p_lua_pushnumber(L, count);
        return 1;
    }
    if (ordinal > count) {
        p_lua_pushnil(L);
        return 1;
    }
    velocity_record *r = &trace->records[(unsigned)ordinal - 1];
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", trace->tick);
    status_hex_u64(&row, "source", r->source);
    status_hex64(&row, "time", r->time);
    status_key(&row, "input");
    for (unsigned i = 0; i < 8; i++) {
        status_append_hex_digits(&row, r->input[i], 8);
    }
    status_key(&row, "before");
    for (unsigned i = 0; i < 8; i++) {
        status_append_hex_digits(&row, r->before[i], 8);
    }
    status_key(&row, "after");
    for (unsigned i = 0; i < 8; i++) {
        status_append_hex_digits(&row, r->after[i], 8);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/traces/velocity/rust_check.h"
#endif
#else
#include "diagnostics/traces/velocity/rust_lua.h"
#endif
