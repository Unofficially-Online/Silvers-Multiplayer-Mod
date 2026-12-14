/* Params trace, Lua surface: gate.params(ship, n) is the PARAMS row of the ship's n-th call this step,
 * gate.params(ship, 0) their count.
 * Turn on: native_gate_params_diag (boot option bit 32768).
 * Module: diagnostics/traces/params_trace.h. History: docs/native/history/params_trace.md */

#ifndef X4MP_RUST_PARAMS_TRACE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Rows ---- */

static int lua_params(lua_State *L) {
    double actor = p_lua_tonumber(L, 1), ordinal = p_lua_tonumber(L, 2);
    if (!params_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor) ||
        ordinal < 0 || ordinal > PARAMS_TRACE_MAX || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    params_trace *trace = &params_traces[(unsigned)actor - 1];
    unsigned count = trace->tick == stats.issued ? trace->count : 0;
    if (ordinal == 0) {
        p_lua_pushnumber(L, count);
        return 1;
    }
    if (ordinal > count) {
        p_lua_pushnil(L);
        return 1;
    }
    params_record *r = &trace->records[(unsigned)ordinal - 1];
    char out[768];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", trace->tick);
    status_hex_u64(&row, "source", r->source);
    status_int(&row, "destination", r->destination);
    status_uint(&row, "base", r->base);
    status_hex64(&row, "time", r->time);
    status_uint(&row, "view", r->view);
    status_hex64(&row, "rng_before", r->rng_before);
    status_hex64(&row, "rng_after", r->rng_after);
    status_key(&row, "flags");
    status_append_hex_digits(&row, r->flags[0], 2);
    status_append_hex_digits(&row, r->flags[1], 2);
    status_append_hex_digits(&row, r->flags[2], 2);
    status_append_hex_digits(&row, r->flags[3], 2);
    status_key(&row, "values");
    for (unsigned i = 0; i < 24; i++) {
        status_append_hex_digits(&row, r->values[i], 8);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/traces/params_trace/rust_check.h"
#endif
#else
#include "diagnostics/traces/params_trace/rust_lua.h"
#endif
