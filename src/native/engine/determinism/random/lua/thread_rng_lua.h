/* Thread RNG (Lua): gate.thread_rng(), the census row of determinism/random/thread_rng.h.
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/thread_rng.md */

/* ---- The census ---- */

static int lua_thread_rng(lua_State *L) {
    static char out[24576];
    int n = accept_ui() ? thread_rng_census(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
