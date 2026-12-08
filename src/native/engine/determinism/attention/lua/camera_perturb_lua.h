/* Camera perturb (Lua): gate.camera_perturb and gate.camera_perturb_status.
 * Module: determinism/attention/camera_perturb.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/camera_perturb.md */

/* camera_perturb(tick): every admitted tick on the perturbing client. */
static int lua_camera_perturb(lua_State *L) {
    double tick = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(tick) && tick >= 1 && tick < 9007199254740992.0 && floor(tick) == tick &&
                                camera_perturb_apply((uint64_t)tick));
    return 1;
}
static int lua_camera_perturb_status(lua_State *L) {
    char out[384];
    out[0] = 0;
    int n = srow_done("camera_perturb_status", out, sizeof(out),
                      accept_ui() ? camera_perturb_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
