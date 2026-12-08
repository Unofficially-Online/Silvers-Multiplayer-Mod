/* Registry origin identity (Lua): gate.registry_origin_identity(i), one REGISTRY_ORIGIN_IDENTITY row.
 * Module: determinism/creation/registry_origin_identity.h. core/gate.c includes this file where it stood.
 * History: docs/native/history/registry_origin_identity.md */

static int lua_registry_origin_identity(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 1 && index <= REGISTRY_PENDING_CAPACITY &&
        floor(index) == index) {
        n = registry_origin_identity_format((unsigned)index - 1, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
