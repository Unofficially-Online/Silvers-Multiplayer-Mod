/* Company accounts, Lua surface: gate.company_accounts(1) arms the module before the first tick,
 * gate.company_accounts_status() its row (players/factions/company_accounts.h).
 * Turn on: native_gate_company_accounts (on by default).
 * History: docs/native/history/company_accounts.md */

/* ---- Arming and status ---- */

static int lua_company_accounts(lua_State *L) {
    p_lua_pushnumber(L, p_lua_tonumber(L, 1) == 1.0 && accept_ui() && cacc_arm());
    return 1;
}
static int lua_company_accounts_status(lua_State *L) {
    char out[200];
    out[0] = 0;
    int n = srow_done("company_accounts_status", out, sizeof(out), cacc_status(out, sizeof(out)));
    p_lua_pushlstring(L, out, (size_t)(n > 0 ? n : 0));
    return 1;
}
