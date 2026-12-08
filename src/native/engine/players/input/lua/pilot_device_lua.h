/* Pilot device, Lua surface: gate.pilot_device(kind, pad, invert) (players/input/pilot_device.h). The probe
 * arms it after gate.pilot_inputs, before the first admitted tick.
 * Turn on: native_gate_pilot_device = 'kbm' | 'xinput' | 'both' (default false: sessions capture stock).
 * History: docs/native/history/pilot_device.md */

/* ---- Arming ---- */

/* gate.pilot_device(kind, pad, invert): kind 'kbm' | 'xinput' | 'both', XInput controller index 0..3, invert
 * mask (1 pitch, 2 yaw, 4 roll, 8 strafe x, 16 strafe y). After gate.pilot_inputs, before the first admitted
 * tick; an identical rerun after a loading-UI reload succeeds. */
static int lua_pilot_device(lua_State *L) {
    size_t length = 0;
    const char *kind = p_lua_tolstring(L, 1, &length);
    double pad = p_lua_tonumber(L, 2), invert = p_lua_tonumber(L, 3);
    unsigned kinds = kind && !strcmp(kind, "kbm")      ? PILOT_DEVICE_KBM
                     : kind && !strcmp(kind, "xinput") ? PILOT_DEVICE_PAD
                     : kind && !strcmp(kind, "both")   ? PILOT_DEVICE_KINDS
                                                       : 0;
    int ok = kinds && pilot_armed && isfinite(pad) && floor(pad) == pad && pad >= 0 && pad <= 3 &&
             isfinite(invert) && floor(invert) == invert && invert >= 0 && invert <= PILOT_INVERT_KNOWN &&
             (pilot_device_armed || (!stats.issued && GetCurrentThreadId() == ui_thread)) &&
             pilot_device_arm(kinds, (unsigned)pad, (unsigned)invert);
    p_lua_pushnumber(L, ok);
    if (ok) {
        p_lua_pushnumber(L, pilot_device_xinput);
    } else {
        p_lua_pushnil(L);
    }
    return 2;
}
