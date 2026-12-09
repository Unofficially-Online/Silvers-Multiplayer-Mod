/* Map specs, Lua surface: gate.map_specs(1|2), gate.map_specs_status().
 * The probe arms presentation/ui/map_specs.h before the first tick and reads its row.
 * Turn on: native_gate_map_specs (on in every session; 'observe' only counts).
 * History: docs/native/history/map_specs.md */

#ifndef X4MP_RUST_MAP_SPECS /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua).
 *   lua_map_specs(1|2)        1 block, 2 observe: a client's map asks for no view-cache refresh of its own
 *   lua_map_specs_status()    the MAP_SPECS row */

/* ---- Lua bindings ---- */

static int lua_map_specs(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 1 || mode == 2) && mspec_arm((int)mode));
    return 1;
}
static int lua_map_specs_status(lua_State *L) {
    char out[1280];
    out[0] = 0;
    int n = srow_done("map_specs_status", out, sizeof(out), accept_ui() ? mspec_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/map_specs/rust_check.h"
#endif
#else
#include "presentation/ui/map_specs/rust_lua.h"
#endif
