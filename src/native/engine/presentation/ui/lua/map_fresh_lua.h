/* Map fresh, Lua surface: the places this client's map asked for, their refresh at the apply tick, the rows.
 * The probe's map_fresh section sends the wants as input and adds every player's places on every client.
 * Turn on: native_gate_map_fresh (on in every session); native_gate_map_fresh_rows for the diagnostic rows.
 * History: docs/native/history/map_fresh.md */

#ifndef X4MP_RUST_MAP_FRESH /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua).
 *   lua_map_fresh_wants()      what this client's map asked for: ten hex digits each, ',' between; nil none
 *   lua_map_fresh_add(id)      X4's refresh of a place; 1 done, 0 it is not here
 *   lua_map_fresh_row(id)      the diagnostic MAP_FRESH_ROW of a place
 *   lua_map_fresh_status()     the MAP_FRESH row */

/* ---- Lua bindings ---- */

/* A place's ID from the first argument: 0 when it is no runtime ID or the UI is not ready. */
static uint64_t mfresh_arg(lua_State *L) {
    const double v = p_lua_tonumber(L, 1);
    return accept_ui() && isfinite(v) && v >= 1 && v < 1099511627776.0 && floor(v) == v ? (uint64_t)v : 0;
}
static int lua_map_fresh_wants(lua_State *L) {
    char out[1024];
    if (accept_ui() && mfresh_wants(out, sizeof(out))) {
        p_lua_pushlstring(L, out, strlen(out));
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_map_fresh_add(lua_State *L) {
    const uint64_t id = mfresh_arg(L);
    p_lua_pushnumber(L, id && mfresh_add(id));
    return 1;
}
static int lua_map_fresh_row(lua_State *L) {
    const uint64_t id = mfresh_arg(L);
    char out[320];
    int n = id ? mfresh_row(id, out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_map_fresh_status(lua_State *L) {
    char out[320];
    out[0] = 0;
    int n = srow_done("map_fresh_status", out, sizeof(out),
                      accept_ui() ? mfresh_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/map_fresh/rust_check.h"
#endif
#else
#include "presentation/ui/map_fresh/rust_lua.h"
#endif
