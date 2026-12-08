/* Bank watch, Lua surface: gate.bank_watch(saved ID, first, last) configures it; gate.bank_watch_row(i) and
 * gate.bank_watch_status() read it.
 * Turn on: native_gate_bank_watch = {saved ID, first tick, last tick}, off by default, at most 60 ticks.
 * Module: diagnostics/watches/bank_watch_win.h. History: docs/native/history/bank_watch_win.md */

/* ---- Configuration ---- */

static int lua_bank_watch(lua_State *L) {
    size_t length = 0;
    const char *text = p_lua_tolstring(L, 1, &length);
    const double first = p_lua_tonumber(L, 2), last = p_lua_tonumber(L, 3);
    uint64_t id = 0;
    int ok = accept_ui() && text && length == 16 && !bw_configured && !bw_armed && isfinite(first) &&
             isfinite(last) && first >= 1 && last >= first && last - first <= 60 && floor(first) == first &&
             floor(last) == last;
    for (size_t i = 0; ok && i < 16; i++) {
        const char c = text[i];
        ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        id = id * 16 + (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
    }
    if (ok) {
        bw_saved = id;
        bw_first = (uint64_t)first;
        bw_last = (uint64_t)last;
        bw_count = 0;
        bw_configured = 1;
        bw_stage = "configured";
    } else if (accept_ui() && bw_configured && text && length == 16) {
        /* The probe's second arming pass: the same watch again. */
        uint64_t again = 0;
        for (size_t i = 0; i < 16; i++) {
            const char c = text[i];
            again = again * 16 + (uint64_t)(c <= '9' ? c - '0' : c - 'a' + 10);
        }
        ok = again == bw_saved && (uint64_t)first == bw_first && (uint64_t)last == bw_last;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Rows and status ---- */

static int lua_bank_watch_row(lua_State *L) {
    const double index = p_lua_tonumber(L, 1);
    char out[160];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && floor(index) == index) {
        n = bw_text((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_bank_watch_status(lua_State *L) {
    char out[256];
    const int n = accept_ui() ? bw_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
