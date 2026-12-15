/* Attention census, Lua surface: gate.attention_census(N) arms it; gate.attention_census_run(tick) counts
 * once and answers its status, nil when it did not count; gate.attention_census_row(i) reads its rows.
 * Turn on: native_gate_attention_census = N, a count every N ticks (diagnostic, off by default).
 * Module: diagnostics/census/attention_census.h. History: docs/native/history/attention_census.md */

#ifndef X4MP_RUST_ATTENTION_CENSUS /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

static int lua_attention_census(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && acen_arm(p_lua_tonumber(L, 1)));
    return 1;
}

/* ---- Counts and rows ---- */

static int lua_attention_census_run(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    char out[512];
    int n = 0;
    if (accept_ui() && isfinite(tick) && tick >= 0 && acen_run((uint64_t)tick)) {
        n = acen_status(out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_attention_census_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 1048576 && floor(index) == index) {
        n = acen_row((unsigned)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/census/attention_census/rust_check.h"
#endif
#else
#include "diagnostics/census/attention_census/rust_lua.h"
#endif
