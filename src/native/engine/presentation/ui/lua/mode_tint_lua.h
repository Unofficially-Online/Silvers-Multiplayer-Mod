/* Mode tint, Lua surface: gate.mode_tint(activity), gate.mode_tint_look().
 * The UI replay's mode sounds call the first when this client's slot's mode changes; tests read the second.
 * Turn on: no own switch; with native_gate_ui_replay.
 * History: docs/native/history/mode_tint.md */

#ifndef X4MP_RUST_MODE_TINT /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_ui_replay_core.lua, UI thread).
 *   lua_mode_tint(activity)    this client's own slot's tint: 1 travel, 2 long-range scan, 3 scan, 0 X4's
 *                              reset; 1 done
 *   lua_mode_tint_look()       the cockpit tint as drawn, and the counts */

/* ---- Lua bindings ---- */

static int lua_mode_tint(lua_State *L) {
    const double a = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(a) && floor(a) == a && a >= 0 && a < MTINT_MODES ? mtint_apply((int)a) : 0);
    return 1;
}
static int lua_mode_tint_look(lua_State *L) {
    char out[256];
    int n = mtint_look(out, sizeof(out));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/ui/mode_tint/rust_check.h"
#endif
#else
#include "presentation/ui/mode_tint/rust_lua.h"
#endif
