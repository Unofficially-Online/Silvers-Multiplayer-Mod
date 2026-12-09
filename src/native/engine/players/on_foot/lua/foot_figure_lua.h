/* Foot figure, Lua surface: gate.foot_figure_own(id) names this client's own figure; gate.foot_figure_status.
 * The probe calls them once the cue has made the figure (players/on_foot/foot_figure.h).
 * Turn on: with native_gate_foot_avatars (on by default).
 * History: docs/native/history/foot_figure.md */

#ifndef X4MP_RUST_FOOT_FIGURE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming and status ---- */

/* gate.foot_figure_own(id): this client's own player's stand-in figure (0: none), not drawn here. */
static int lua_foot_figure_own(lua_State *L) {
    double id = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && isfinite(id) && id >= 0 && id < 9007199254740992.0 &&
                                floor(id) == id && ffig_own((uint64_t)id));
    return 1;
}
static int lua_foot_figure_status(lua_State *L) {
    char out[160];
    int n = accept_ui() ? ffig_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "players/on_foot/foot_figure/rust_check.h"
#endif
#else
#include "players/on_foot/foot_figure/rust_lua.h"
#endif
