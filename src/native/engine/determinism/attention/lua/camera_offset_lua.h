/* Camera offset (Lua): gate.camera_offset and gate.camera_offset_status.
 * Module: determinism/attention/camera_offset.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/camera_offset.md */

/* camera_offset(tick, x, y, z): every admitted tick on the named client; the offset in metres. */
static int lua_camera_offset(lua_State *L) {
    double tick = p_lua_tonumber(L, 1), x = p_lua_tonumber(L, 2), y = p_lua_tonumber(L, 3),
           z = p_lua_tonumber(L, 4);
    p_lua_pushnumber(L, isfinite(tick) && tick >= 1 && tick < 9007199254740992.0 && floor(tick) == tick &&
                                camoff_apply((uint64_t)tick, x, y, z));
    return 1;
}
static int lua_camera_offset_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("camera_offset_status", out, sizeof(out),
                      accept_ui() ? camoff_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
