/* Speak timer, Lua functions: gate.speak_timer() arms it before the first step; speak_timer_status() reads
 * it.
 * Module: determinism/scripts/npc/speak_timer.h. */

#ifndef X4MP_RUST_SPEAK_TIMER /* the C Lua methods; Rust: rust_lua.h */
static int lua_speak_timer(lua_State *L) {
    p_lua_pushnumber(L, speak_timer_arm());
    return 1;
}
static int lua_speak_timer_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("speak_timer_status", out, sizeof(out),
                      accept_ui() ? speak_timer_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/scripts/npc/speak_timer/rust_check.h"
#endif
#else
#include "determinism/scripts/npc/speak_timer/rust_lua.h"
#endif
