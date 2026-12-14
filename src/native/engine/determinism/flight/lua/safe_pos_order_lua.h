/* Safe position order (Lua): gate.safe_pos_order, gate.safe_pos_dump and gate.safe_pos_order_status
 * (determinism/flight/safe_pos_order.h). The probe (tools/dev/native_gate_probe.lua) calls them on the UI
 * thread. core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/safe_pos_order.md */

/* ---- Arming ---- */

/* gate.safe_pos_order(sort): 1 sorts the GetSafePos solver's boxes at its entry; 0 hooks it for the dump. */
static int lua_safe_pos_order(lua_State *L) {
    const double sort = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, (sort == 0.0 || sort == 1.0) && spo_arm(sort == 1.0));
    return 1;
}
/* gate.safe_pos_dump(from, to): SAFE_POS_DUMP rows for the solver calls in ticks from..to (diagnostic; before
 * the arming). */
static int lua_safe_pos_dump(lua_State *L) {
    const int ok = spo_dump_set(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2));
    if (ok) {
        spo_dump_sink = crash_note_write;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Status ---- */

/* gate.safe_pos_order_status(): the SAFE_POS_ORDER row, or nil. */
static int lua_safe_pos_order_status(lua_State *L) {
    char out[320];
    int n = accept_ui() ? spo_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
