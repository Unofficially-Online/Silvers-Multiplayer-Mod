/* Status row cut, Lua surface: gate.status_rows_status() lists the status rows cut at their buffers.
 * Always on: no switch.
 * Module: diagnostics/status_row.h. History: docs/native/history/status_row.md */

#ifndef X4MP_RUST_STATUS_ROW /* the C Lua methods; Rust: rust_lua.h */
/* ---- Status ---- */

static int lua_status_rows_status(lua_State *L) {
    char out[1536];
    const int n = srow_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/status_row/rust_check.h"
#endif
#else
#include "diagnostics/status_row/rust_lua.h"
#endif
