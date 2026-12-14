/* Area jobs (Lua): gate.area_jobs, area_jobs_defer, area_jobs_slow, area_jobs_row and area_jobs_status.
 * Module: determinism/threads/area_jobs.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/area_jobs.md */

#ifndef X4MP_RUST_AREA_JOBS /* the C Lua methods; Rust: rust_lua.h */
/* area_jobs(1), once the pilot modules are armed. */
static int lua_area_jobs(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && areaj_arm());
    return 1;
}
/* area_jobs_defer(on): native_gate_area_jobs_defer, a session default; 1 when set. */
static int lua_area_jobs_defer(lua_State *L) {
    double on = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && areaj_defer_set(on != 0.0));
    return 1;
}
/* area_jobs_slow(ms), test only: every deferred area job of this client first sleeps ms on its job thread. */
static int lua_area_jobs_slow(lua_State *L) {
    double ms = p_lua_tonumber(L, 1);
    int ok = accept_ui() && isfinite(ms) && ms >= 0 && ms <= 20000 && floor(ms) == ms;
    if (ok) {
        areaj_slow_ms = (unsigned)ms;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* The next AREA_JOB_ROW, or nil. */
static int lua_area_jobs_row(lua_State *L) {
    char out[512];
    int n = accept_ui() ? areaj_row_next(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_area_jobs_status(lua_State *L) {
    char out[512];
    int n = areaj_status(out, sizeof(out));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/threads/area_jobs/rust_check.h"
#endif
#else
#include "determinism/threads/area_jobs/rust_lua.h"
#endif
