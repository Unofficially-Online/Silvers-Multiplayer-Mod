/* Body pose (Lua): gate.body_pose(mode), gate.body_pose_status() and gate.body_pose_row(i)
 * (determinism/physics/body_pose.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/body_pose.md */

#ifndef X4MP_RUST_BODY_POSE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* mode: 'sim' or 'observe' (native_gate_body_pose); 1 armed. */
static int lua_body_pose(lua_State *L) {
    const char *mode = p_lua_tolstring(L, 1, NULL);
    int m = mode && !strcmp(mode, "sim")       ? BPOSE_SIM
            : mode && !strcmp(mode, "observe") ? BPOSE_OBSERVE
                                               : BPOSE_OFF;
    p_lua_pushnumber(L, m != BPOSE_OFF && bpose_arm(m));
    return 1;
}
/* gate.body_pose_refs(1|0): native_gate_body_pose_refs, before gate.body_pose('sim'); 1 set, 0 refused. Once
 * armed only an identical rerun (after a loading-UI reload) is accepted. */
static int lua_body_pose_refs(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    const int ok = (on == 0 || on == 1) && accept_ui() && (!bpose_installed || bpose_refs == (on == 1));
    if (ok) {
        bpose_refs = on == 1;
    }
    p_lua_pushnumber(L, ok ? 1 : 0);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_body_pose_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("body_pose_status", out, sizeof(out), accept_ui() ? bpose_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_body_pose_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[640];
    int n = accept_ui() && isfinite(index) && index >= 0 && floor(index) == index
                    ? bpose_row_text((uint64_t)index, out, sizeof(out))
                    : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/physics/body_pose/rust_check.h"
#endif
#else
#include "determinism/physics/body_pose/rust_lua.h"
#endif
