/* The arming calls of two neighbours the probe makes right after gate.ui_guard: gate.ui_compslot,
 * gate.ui_compslot_talk (presentation/ui/menus/ui_compslot.h) and gate.ui_reload_hold
 * (players/ui_reload_hold.h). Included by presentation/ui/replay/ui_guard/ui_guard_lua.h at the spot
 * they stood, so they stay C when the guard is in Rust. Every call runs on X4's UI thread. */

/* gate.ui_compslot(): the interact menu's PerformCompSlotPlayerAction, captured and replayed by the
 * action's class. 1, or 0 and the reason. */
static int lua_ui_compslot(lua_State *L) {
    uirep_refuse("arguments");
    uics_lua_number = (double (*)(
            void *, int))p_lua_tonumber; /* PerformAction's arguments (the instant action's claim) */
    const int ok = accept_ui() && !stats.issued && uics_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, uirep_arm_why, strlen(uirep_arm_why));
    return 2;
}
/* gate.ui_compslot_talk(): the person this client's player clicked on foot since the last call.
 * Its runtime ID in decimal; nil for none. */
static int lua_ui_compslot_talk(lua_State *L) {
    char text[24];
    const uint64_t person = accept_ui() && uics_armed ? uics_talk_take() : 0;
    if (!person) {
        p_lua_pushnil(L);
        return 1;
    }
    const int n = snprintf(text, sizeof(text), "%llu", (unsigned long long)person);
    p_lua_pushlstring(L, text, (size_t)n);
    return 1;
}
/* gate.ui_reload_hold(): X4's UI reloads wait for the session's end. 1, or 0 and the reason. */
static int lua_ui_reload_hold(lua_State *L) {
    const int ok = accept_ui() && uirh_arm();
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, uirh_why, strlen(uirh_why));
    return 2;
}
