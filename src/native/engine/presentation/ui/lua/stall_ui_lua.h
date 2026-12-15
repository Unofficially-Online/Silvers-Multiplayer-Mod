/* Stall UI, Lua surface: gate.stall_view() (presentation/ui/stall_ui.h; C only, in both builds).
 * Entry point (tools/dev/native_gate_syncview.lua, inside an extra frame's UI pass): the waiting time and
 * this player's last press while a permit is late. On the next admitted step it returns no picture, so the
 * HUD clears immediately. Returns nothing outside an extra frame or without a picture, else
 * wait_ms, kind, serial, x, y, the press's age in ms (0 without a press), the completed step. */
static int lua_stall_view(lua_State *L) {
    if (!InterlockedCompareExchange(&uif_extra, 0, 0) || !accept_ui() || !stats.active ||
        (!stall_frame.wait_ms && !stall_frame.press.kind)) {
        return 0;
    }
    const stall_press *press = &stall_frame.press;
    p_lua_pushnumber(L, stall_frame.wait_ms);
    p_lua_pushnumber(L, press->kind);
    p_lua_pushnumber(L, press->serial);
    p_lua_pushnumber(L, press->x);
    p_lua_pushnumber(L, press->y);
    p_lua_pushnumber(L, press->kind ? (DWORD)GetTickCount64() - press->at : 0);
    p_lua_pushnumber(L, (double)stats.completed);
    return 7;
}
