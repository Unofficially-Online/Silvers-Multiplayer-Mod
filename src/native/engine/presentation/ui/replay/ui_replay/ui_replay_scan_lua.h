/* UI replay's scan trace, Lua surface: gate.scan_trace(), slot 1's soft target as the receipts met it.
 * Part of presentation/ui/replay/ui_replay.h's Lua surface; its other calls are in ui_replay_lua.h beside it.
 * Turn on: with native_gate_ui_replay (on in every session).
 * History: docs/native/history/ui_replay.md */

/* Entry points.
 *   lua_scan_trace()    tools/dev/native_gate_ui_replay_core.lua: the trace as text, nil when empty */

/* ---- Lua bindings ---- */

static int lua_scan_trace(lua_State *L) {
    char text[1024];
    int n = uirep_target_trace_text(text, sizeof(text));
    if (n > 0) {
        p_lua_pushlstring(L, text, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
