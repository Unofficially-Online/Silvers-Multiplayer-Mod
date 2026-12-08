/* Nav octree sites (Lua): gate.nav_octree_sites, gate.nav_octree_sites_status and gate.nav_octree_site_row
 * (determinism/navigation/nav_octree_sites.h). The probe (tools/dev/native_gate_probe.lua) calls them on the
 * UI thread. core/gate.c includes this file where these functions stood in the unit.
 * History: docs/native/history/nav_octree_sites.md */

/* ---- Arming ---- */

/* gate.nav_octree_sites(): count per site in the nav octree's stubs ('deadline' or 'agreed' installed). */
static int lua_nav_octree_sites(lua_State *L) {
    p_lua_pushnumber(L, nos_arm(noct_installed && noct_mode >= NOCT_DEADLINE));
    return 1;
}

/* ---- Status and rows ---- */

/* gate.nav_octree_sites_status(): the NAV_OCTREE_SITES row, or nil. */
static int lua_nav_octree_sites_status(lua_State *L) {
    char out[768];
    int n = accept_ui() ? nos_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* gate.nav_octree_site_row(index): the NAV_OCTREE_SITE row of table entry index, or nil. */
static int lua_nav_octree_site_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[320];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = nos_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
