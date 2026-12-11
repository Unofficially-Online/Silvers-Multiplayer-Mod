/* Path budget (Lua): gate.path_budget and gate.path_budget_status (determinism/navigation/path_budget.h).
 * The probe (tools/dev/native_gate_probe.lua) calls them on the UI thread. core/gate.c includes this file
 * where these functions stood in the unit.
 * History: docs/native/history/path_budget.md */

#ifndef X4MP_RUST_PATH_BUDGET /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.path_budget(N): N full agent updates per batch and pass (native_gate_path_budget); 1 armed. */
static int lua_path_budget(lua_State *L) {
    double n = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(n) && n >= 1 && n <= PBUD_MAX && floor(n) == n && pbud_arm((unsigned)n));
    return 1;
}
/* gate.path_budget_status(): the PATH_BUDGET row, or nil. */
static int lua_path_budget_status(lua_State *L) {
    char out[160];
    out[0] = 0;
    int n = srow_done("path_budget_status", out, sizeof(out),
                      accept_ui() ? pbud_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/path_budget/rust_check.h"
#endif
#else
#include "determinism/navigation/path_budget/rust_lua.h"
#endif
