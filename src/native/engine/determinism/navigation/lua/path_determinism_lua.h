/* Path determinism (Lua): gate.path_determinism, gate.path_determinism_restamp, gate.path_determinism_fast,
 * gate.path_determinism_early and gate.path_determinism_status (determinism/navigation/path_determinism.h).
 * The probe (tools/dev/native_gate_probe.lua) calls them on the UI thread, before the first admitted frame.
 * core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/path_determinism.md */

#ifndef X4MP_RUST_PATH_DETERMINISM /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.path_determinism(mask): bit 1 the walk, bit 2 the pass's clock budget lifted; 1 armed. */
static int lua_path_determinism(lua_State *L) {
    double mask = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(mask) && mask >= 1 && mask <= 3 && floor(mask) == mask &&
                                path_det_arm((unsigned)mask));
    return 1;
}
/* gate.path_determinism_restamp(): native_gate_nav_walk_stamp, after the walk is armed. */
static int lua_path_determinism_restamp(lua_State *L) {
    p_lua_pushnumber(L, path_det_restamp_arm());
    return 1;
}
/* gate.path_determinism_fast(mode): native_gate_path_det_fast, 1 on or 2 check. */
static int lua_path_determinism_fast(lua_State *L) {
    const double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(mode) && (mode == 1 || mode == 2) ? path_det_fast_arm((unsigned)mode) : 0);
    return 1;
}
/* gate.path_determinism_early(every, count): native_gate_nav_early_read, a test's early reader. */
static int lua_path_determinism_early(lua_State *L) {
    const double every = p_lua_tonumber(L, 1), count = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, isfinite(every) && isfinite(count) && every >= 1 && count >= 1 && every <= 100000 &&
                                count <= 64 && floor(every) == every && floor(count) == count &&
                                path_det_early_arm((unsigned)every, (unsigned)count));
    return 1;
}

/* ---- Status ---- */

/* gate.path_determinism_status(): the PATH_DETERMINISM row, or nil. */
static int lua_path_determinism_status(lua_State *L) {
    char out[3200];
    out[0] = 0;
    int n = srow_done("path_determinism_status", out, sizeof(out),
                      accept_ui() ? path_det_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/path_determinism/rust_check.h"
#endif
#else
#include "determinism/navigation/path_determinism/rust_lua.h"
#endif
