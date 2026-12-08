/* Camera anchor (Lua): gate.camera_anchor, gate.camera_anchor_keys and gate.camera_anchor_status.
 * Module: determinism/attention/camera_anchor.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/camera_anchor.md */

/* camera_anchor(tick, slot, back, up[, orbit]): back and up in metres for the chase view.
 * Both 0 keep the camera's local PosRot.
 * Orbit 1 lets the keypad turn the chase rig, fixed from the first call. */
static int lua_camera_anchor(lua_State *L) {
    double tick = p_lua_tonumber(L, 1), slot = p_lua_tonumber(L, 2), back = p_lua_tonumber(L, 3),
           up = p_lua_tonumber(L, 4), orbit = p_lua_tonumber(L, 5);
    int ok = isfinite(tick) && tick >= 1 && tick < 9007199254740992.0 && floor(tick) == tick &&
             isfinite(slot) && slot >= 1 && slot <= VIEW_MAX && floor(slot) == slot &&
             (orbit == 0 || orbit == 1);
    if (ok && !camfol_calls) {
        camfol_orbit = orbit == 1;
    } else if (ok && camfol_orbit != (orbit == 1)) {
        ok = camfol_fail("orbit");
    }
    p_lua_pushnumber(L, ok && camfol_apply((uint64_t)tick, (unsigned)slot, back, up));
    return 1;
}
/* Virtual keys: modifier, yaw left, yaw right, pitch up, pitch down, zoom in, zoom out, reset. */
static int lua_camera_anchor_keys(lua_State *L) {
    int keys[CAMFOL_KEYS], ok = 1;
    for (unsigned i = 0; i < CAMFOL_KEYS; i++) {
        double v = p_lua_tonumber(L, (int)i + 1);
        ok = ok && isfinite(v) && floor(v) == v;
        keys[i] = ok ? (int)v : -1;
    }
    p_lua_pushnumber(L, ok && camfol_keys_set(keys));
    return 1;
}
static int lua_camera_anchor_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("camera_anchor_status", out, sizeof(out),
                      accept_ui() ? camfol_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
