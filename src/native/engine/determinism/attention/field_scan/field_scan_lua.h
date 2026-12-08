/* Field scan (Lua): gate.field_scan_status. gate.region_camera('field_scan') arms the module.
 * Module: determinism/attention/field_scan.h. core/gate.c includes this file where it stood.
 * History: docs/native/history/field_scan.md */

static int lua_field_scan_status(lua_State *L) {
    char out[1536];
    out[0] = 0;
    int n = srow_done("field_scan_status", out, sizeof(out), accept_ui() ? fsc_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
