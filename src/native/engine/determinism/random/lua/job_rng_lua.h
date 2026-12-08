/* Job RNG (Lua): gate.job_rng(mode), gate.job_rng_status() and gate.job_rng_row(i)
 * (determinism/random/job_rng.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/job_rng.md */

/* ---- Arming ---- */

/* mode: 'key' or 'observe'. */
static int lua_job_rng(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    int m = mode && length == 3 && !memcmp(mode, "key", 3)       ? JOB_RNG_KEY
            : mode && length == 7 && !memcmp(mode, "observe", 7) ? JOB_RNG_OBSERVE
                                                                 : -1;
    p_lua_pushnumber(L, m >= 0 && job_rng_arm(m));
    return 1;
}

/* ---- Status and rows ---- */

static int lua_job_rng_status(lua_State *L) {
    char out[768];
    out[0] = 0;
    int n = srow_done("job_rng_status", out, sizeof(out), accept_ui() ? job_rng_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_job_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[384];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = job_rng_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
