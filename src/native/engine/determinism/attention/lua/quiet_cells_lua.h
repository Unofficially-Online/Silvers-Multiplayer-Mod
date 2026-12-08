/* Quiet cells (Lua): gate.quiet_cells_status. gate.region_camera('quiet_cells') arms the module.
 * Module: determinism/attention/quiet_cells.h. core/gate.c includes this file where it stood.
 * History: docs/native/history/quiet_cells.md */

static int lua_quiet_cells_status(lua_State *L) {
    char out[1024];
    out[0] = 0;
    int n = srow_done("quiet_cells_status", out, sizeof(out), accept_ui() ? qc_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
