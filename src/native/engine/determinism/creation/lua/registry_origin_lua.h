/* Registry origin (Lua): gate.registry_origin(i), one origin row at the stop drain.
 * Module: determinism/creation/registry_origin.h. core/gate.c includes this file where it stood.
 * History: docs/native/history/registry_origin.md */

static int lua_registry_origin(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1536];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 1 && index <= REGISTRY_PENDING_CAPACITY &&
        floor(index) == index) {
        n = registry_origin_format((unsigned)index - 1, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
