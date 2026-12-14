/* Display clock, Lua surface: gate.display_clock(1|0), gate.display_clock_status().
 * The probe turns on presentation/render/display_clock.h before the start and reads its row.
 * Turn on: native_gate_display_clock (on in every session; {slots}: the probe arms those clients only).
 * History: docs/native/history/display_clock.md */

#ifndef X4MP_RUST_DISPLAY_CLOCK /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_display_clock(1|0)       the display clock for named draws on or off; 1 when set
 *   lua_display_clock_status()   the DISPLAY_CLOCK row */

/* ---- Lua bindings ---- */

static int lua_display_clock(lua_State *L) {
    double mode = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, accept_ui() && (mode == 0 || mode == 1) && dclk_arm((int)mode));
    return 1;
}
static int lua_display_clock_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("display_clock_status", out, sizeof(out),
                      accept_ui() ? dclk_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "presentation/render/display_clock/rust_check.h"
#endif
#else
#include "presentation/render/display_clock/rust_lua.h"
#endif
