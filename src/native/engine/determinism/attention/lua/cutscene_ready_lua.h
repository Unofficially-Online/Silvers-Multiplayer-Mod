/* Cutscene ready, Lua surface: gate.cutscene_ready(), gate.cutscene_ready_status() and
 * gate.cutscene_ready_row() (determinism/attention/cutscene_ready.h).
 * Turn on: native_gate_cutscene_ready = true, with serial pathing (on in every session).
 * History: docs/native/history/cutscene_ready.md */

#ifndef X4MP_RUST_CUTSCENE_READY /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming, status and rows ---- */

/* gate.cutscene_ready(): a cutscene is ready 2.0 s of game time after the first pass that sees it. Before the
 * first tick, with serial pathing. */
static int lua_cutscene_ready(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && cr_arm());
    return 1;
}
/* gate.cutscene_ready_status(): its row, or its stage. */
static int lua_cutscene_ready_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("cutscene_ready_status", out, sizeof(out),
                      accept_ui() ? cr_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushlstring(L, cr_stage, strlen(cr_stage));
    }
    return 1;
}
/* gate.cutscene_ready_row(): the next posted cutscene (tick= id= key=), nil when none. */
static int lua_cutscene_ready_row(lua_State *L) {
    const char *row = accept_ui() ? cr_take_row() : NULL;
    if (row) {
        p_lua_pushlstring(L, row, strlen(row));
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/cutscene_ready/rust_check.h"
#endif
#else
#include "determinism/attention/cutscene_ready/rust_lua.h"
#endif
