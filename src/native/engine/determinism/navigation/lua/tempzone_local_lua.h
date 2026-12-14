/* Temporary zones local (Lua): gate.tempzone_local, gate.tempzone_local_status and gate.tempzone_local_course
 * (determinism/navigation/tempzone_local.h). The probe (tools/dev/native_gate_probe.lua) and the UI replay
 * core (tools/dev/native_gate_ui_replay_core.lua) call them on the UI thread. core/gate.c includes this file
 * where these functions stood in the unit.
 * History: docs/native/history/tempzone_local.md */

#ifndef X4MP_RUST_TEMPZONE_LOCAL /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* gate.tempzone_local(1): after runtime_ids_local, before the load; 1 armed. */
static int lua_tempzone_local(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && tzl_arm());
    return 1;
}

/* ---- Status ---- */

/* gate.tempzone_local_status(): the module's counters, or nil. */
static int lua_tempzone_local_status(lua_State *L) {
    char out[1280];
    out[0] = 0;
    int n = srow_done("tempzone_local_status", out, sizeof(out),
                      accept_ui() ? tzl_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.tempzone_local_course(): how many of this client's own GetZoneAt answers handed the sector back, and
 * the last one's sector (a runtime ID). */
static int lua_tempzone_local_course(lua_State *L) {
    p_lua_pushnumber(L, (double)InterlockedCompareExchange64(&tzl_course_seq, 0, 0));
    p_lua_pushnumber(L, (double)(uint64_t)InterlockedCompareExchange64(&tzl_course_sector, 0, 0));
    return 2;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/tempzone_local/rust_check.h"
#endif
#else
#include "determinism/navigation/tempzone_local/rust_lua.h"
#endif
