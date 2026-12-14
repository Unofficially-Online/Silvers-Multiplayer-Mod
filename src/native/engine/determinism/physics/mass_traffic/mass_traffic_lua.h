/* Mass traffic (Lua): gate.mass_traffic(mode), gate.region_pass(mode), gate.pass_stride(n),
 * gate.region_pass_start() and their status rows (determinism/physics/mass_traffic.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/mass_traffic.md */

#ifndef X4MP_RUST_MASS_TRAFFIC /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* n: native_gate_pass_stride, 1..MT_STRIDE_MAX. */
static int lua_pass_stride(lua_State *L) {
    double n = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(n) && n >= 1 && n <= MT_STRIDE_MAX && floor(n) == n &&
                                mt_stride_arm((unsigned)n));
    return 1;
}
/* native_gate_region_pass_start. */
static int lua_region_pass_start(lua_State *L) {
    p_lua_pushnumber(L, mt_region_own_arm());
    return 1;
}
/* mode: 'sync' or 'observe'. */
static int lua_mass_traffic(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 4 && !memcmp(mode, "sync", 4)      ? MT_SYNC
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? MT_OBSERVE
                                                                 : MT_OFF;
    p_lua_pushnumber(L, m != MT_OFF && mt_arm(m));
    return 1;
}
/* mode: 'sync' or 'observe'. */
static int lua_region_pass(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 4 && !memcmp(mode, "sync", 4)      ? MT_SYNC
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? MT_OBSERVE
                                                                 : MT_OFF;
    p_lua_pushnumber(L, m != MT_OFF && mt_region_arm(m));
    return 1;
}

/* ---- Status ---- */

static int lua_region_pass_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("region_pass_status", out, sizeof(out),
                      accept_ui() ? mt_region_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_mass_traffic_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("mass_traffic_status", out, sizeof(out), accept_ui() ? mt_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/mass_traffic/rust_check.h"
#endif
#else
#include "determinism/physics/mass_traffic/rust_lua.h"
#endif
