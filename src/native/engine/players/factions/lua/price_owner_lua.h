/* Price owner, Lua surface: gate.price_owner(1) arms the module before the first tick,
 * gate.price_owner_status() its row (players/factions/price_owner.h).
 * Turn on: native_gate_price_owner (on by default).
 * History: docs/native/history/price_owner.md */

/* ---- Arming and status ---- */

static int lua_price_owner(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && pown_arm());
    return 1;
}
static int lua_price_owner_status(lua_State *L) {
    char out[1024]; /* the widest row (three lists of seven 64-bit counters) needs ~700 bytes */
    out[0] = 0;
    int n = srow_done("price_owner_status", out, sizeof(out), pown_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
