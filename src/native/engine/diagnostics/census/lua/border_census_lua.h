/* Border census, Lua surface: gate.border_census() arms it, gate.border_census_status() reads its row,
 * gate.border_row(i) its pair rows.
 * Turn on: native_gate_border_census = true (diagnostic, off by default).
 * Module: diagnostics/census/border_census.h. History: docs/native/history/border_census.md */

#ifndef X4MP_RUST_BORDER_CENSUS /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

static int lua_border_census(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && bord_arm());
    return 1;
}

/* ---- Status and rows ---- */

static int lua_border_census_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("border_census_status", out, sizeof(out),
                      accept_ui() ? bord_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_border_row(lua_State *L) {
    double i = p_lua_tonumber(L, 1);
    char out[256];
    int n = accept_ui() && isfinite(i) && i >= 0 && i < BORD_ROWS
                    ? bord_row_text((unsigned)i, out, sizeof(out))
                    : -1;
    if (n < 0) {
        p_lua_pushnil(L);
    } else {
        p_lua_pushlstring(L, out, (size_t)n);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/census/border_census/rust_check.h"
#endif
#else
#include "diagnostics/census/border_census/rust_lua.h"
#endif
