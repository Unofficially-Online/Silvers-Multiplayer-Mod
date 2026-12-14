/* Path pass (Lua): gate.path_pass_status (determinism/navigation/path_pass.h).
 * The module is armed by gate.path_parallel's fifth argument (navigation/path_parallel/path_parallel_lua.h).
 * The probe (tools/dev/native_gate_probe.lua) calls it on the UI thread. core/gate.c includes this file
 * where the function stood in the unit.
 * History: docs/native/history/path_pass.md */

#ifndef X4MP_RUST_PATH_PASS /* the C Lua methods; Rust: rust_lua.h */
/* ---- Status ---- */

/* gate.path_pass_status(): the PATH_PASS row, or nil. */
static int lua_path_pass_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("path_pass_status", out, sizeof(out), accept_ui() ? ppass_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/navigation/path_pass/rust_check.h"
#endif
#else
#include "determinism/navigation/path_pass/rust_lua.h"
#endif
