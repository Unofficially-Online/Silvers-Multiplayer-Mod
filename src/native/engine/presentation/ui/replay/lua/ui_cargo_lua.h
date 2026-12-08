/* UI cargo, Lua surface: gate.ui_cargo(mode), gate.ui_cargo_status(), gate.ui_cargo_row(i).
 * The probe arms presentation/ui/replay/ui_cargo.h before the first admitted frame and reads its rows.
 * Turn on: native_gate_ui_cargo = 'block' | 'observe' (off; native_gate_ui_lazy does this now).
 * History: docs/native/history/ui_cargo.md */

/* Entry points (all from tools/dev/native_gate_probe.lua, UI thread).
 *   lua_ui_cargo(mode)       'block' or 'observe'; 1 armed
 *   lua_ui_cargo_status()    the ui_cargo_status row
 *   lua_ui_cargo_row(i)      UI_CARGO_ROW i, nil past the last */

/* ---- Lua bindings ---- */

static int lua_ui_cargo(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 5 && !memcmp(mode, "block", 5)     ? UIC_BLOCK
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? UIC_OBSERVE
                                                                 : -1;
    p_lua_pushnumber(L, m > 0 && uic_arm(m));
    return 1;
}
static int lua_ui_cargo_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("ui_cargo_status", out, sizeof(out), accept_ui() ? uic_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_ui_cargo_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = uic_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
