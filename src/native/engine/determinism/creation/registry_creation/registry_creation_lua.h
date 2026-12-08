/* Registry creation (Lua): gate.registry_creation_config, _status, _identity and _operation.
 * Module: determinism/creation/registry_creation.h. core/gate.c includes this file where they stood.
 * History: docs/native/history/registry_creation.md */

/* registry_creation_config(marker, manifest, preimage): before the first tick.
 * A refusal in a running session stops the gate (75). */
static int lua_registry_creation_config(lua_State *L) {
    size_t ml = 0, rl = 0, pl = 0;
    const char *marker = p_lua_tolstring(L, 1, &ml), *manifest = p_lua_tolstring(L, 2, &rl),
               *preimage = p_lua_tolstring(L, 3, &pl);
    int ok = registry_creation_configure(marker, ml, manifest, rl, preimage, pl);
    if (!ok && stats.active) {
        finish(75);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_registry_creation_status(lua_State *L) {
    char out[1024];
    int n = accept_ui() ? registry_creation_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* registry_creation_identity(index 1..4, part 0..2): one part of a closed identity record's row. */
static int lua_registry_creation_identity(lua_State *L) {
    double index = p_lua_tonumber(L, 1), part = p_lua_tonumber(L, 2);
    char out[1536];
    int n = 0;
    if (accept_ui() && isfinite(index) && floor(index) == index && index >= 1 && index <= 4 &&
        isfinite(part) && floor(part) == part && part >= 0 && part <= 2) {
        n = registry_creation_identity_format((unsigned)index, (unsigned)part, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* registry_creation_operation(index 1..256): one captured operation's row. */
static int lua_registry_creation_operation(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[1536];
    int n = 0;
    if (accept_ui() && isfinite(index) && floor(index) == index && index >= 1 && index <= 256) {
        n = registry_creation_operation_format((unsigned)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
