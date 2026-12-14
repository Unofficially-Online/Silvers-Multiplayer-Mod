/* Macro arena (Lua): gate.macro_arena, gate.macro_arena_status and gate.macro_arena_row.
 * Module: determinism/creation/macro_arena.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/macro_arena.md */

#ifndef X4MP_RUST_MACRO_ARENA /* the C Lua methods; Rust: rust_lua.h */
/* From the probe, before the load: macros in id hash order. */
static int lua_macro_arena(lua_State *L) {
    p_lua_pushnumber(L, ma_arm());
    return 1;
}
static int lua_macro_arena_status(lua_State *L) {
    char out[512];
    int n = accept_ui() ? ma_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* macro_arena_row(i): the audit's row i.
 * The drain audits the database too, on the thread that creates macros. */
static int lua_macro_arena_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui()) {
        ma_on_drain();
    }
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = ma_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/creation/macro_arena/rust_check.h"
#endif
#else
#include "determinism/creation/macro_arena/rust_lua.h"
#endif
