/* Registry MD (Lua): gate.registry_md(i), one REGISTRY_MD row at the stop drain.
 * Module: determinism/creation/registry_md.h. core/gate.c includes this file where it stood.
 * History: docs/native/history/registry_md.md */

static int lua_registry_md(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[768];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 1 && index <= REGISTRY_MD_CAPACITY &&
        floor(index) == index) {
        n = registry_md_format((unsigned)index - 1, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
