/* Worker layout (Lua): gate.worker_layout and gate.worker_layout_status.
 * Module: determinism/threads/worker_layout.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/worker_layout.md */

#ifndef X4MP_RUST_WORKER_LAYOUT /* the C Lua methods; Rust: rust_lua.h */
/* worker_layout(W[, P]): native_gate_worker_layout, from the probe before the load.
 * P, test only: first lay the batches out as X4 does on a PC with P workers. */
static int lua_worker_layout(lua_State *L) {
    double w = p_lua_tonumber(L, 1), pc = p_lua_tonumber(L, 2);
    int ok = accept_ui() && isfinite(w) && w >= WLAY_MIN && w <= WLAY_MAX && floor(w) == w && isfinite(pc) &&
             (pc == 0 || (pc >= WLAY_MIN && pc <= WLAY_MAX)) && floor(pc) == pc;
    p_lua_pushnumber(L, ok && wlay_arm((unsigned)w, (unsigned)pc));
    return 1;
}
static int lua_worker_layout_status(lua_State *L) {
    char out[320];
    out[0] = 0;
    int n = srow_done("worker_layout_status", out, sizeof(out), wlay_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/threads/worker_layout/rust_check.h"
#endif
#else
#include "determinism/threads/worker_layout/rust_lua.h"
#endif
