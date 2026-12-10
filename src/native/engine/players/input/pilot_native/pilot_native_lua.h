/* Pilot native, Lua surface: gate.pilot_native(requests) and gate.pilot_native_refusals()
 * (players/input/pilot_native.h): X4's own controls for the 'native' capture source, and the refusals' row.
 * Turn on: the capture source 'native' only; sessions capture through native_gate_pilot_stock.
 * History: docs/native/history/pilot_native.md */

#ifndef X4MP_RUST_PILOT_NATIVE /* the C Lua methods; Rust: rust_lua.h */
/* ---- X4's own controls for the capture ---- */

/* gate.pilot_native(requests): X4's own controls for this client's pilot capture. After gate.pilot_inputs
 * with suppression and without a device, before the first admitted tick; requests 1 also records the
 * PlayerController's own velocity requests for the slot that flies the occupied ship. Identical rerun after a
 * reload: 1. */
static int lua_pilot_native(lua_State *L) {
    double requests = p_lua_tonumber(L, 1);
    int ok = (requests == 0 || requests == 1) && pnat_arm((int)requests);
    p_lua_pushnumber(L, ok);
    return 1;
}
/* gate.pilot_native_refusals(): refused flight actions since the last call, "tick:kind:0xid:NAME:value,..."
 * (nil when none). */
static int lua_pilot_native_refusals(lua_State *L) {
    char out[2048];
    int n = accept_ui() && pnat_armed ? pnat_refusals_text(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/input/pilot_native/rust_check.h"
#endif
#else
#include "players/input/pilot_native/rust_lua.h"
#endif
