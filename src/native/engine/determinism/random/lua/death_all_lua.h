/* Death all (Lua): gate.death_all(), gate.wreck_clock(first, last), gate.wreck_clock_row(i),
 * gate.death_all_row(i) and gate.death_all_status() (determinism/random/death.h, death/death_all.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/death.md */

#ifndef X4MP_RUST_DEATH /* the C Lua methods; Rust: determinism/random/death/rust_lua.h, which death_lua.h includes */
/* ---- Arming ---- */

/* native_gate_death_rng = 'all', after the boot install. */
static int lua_death_all(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && death_all_arm());
    return 1;
}
/* The WRECK_CLOCK rows of ticks first..last (native_gate_wreck_clock_rows). */
static int lua_wreck_clock(lua_State *L) {
    const double a = p_lua_tonumber(L, 1), b = p_lua_tonumber(L, 2);
    p_lua_pushnumber(L, accept_ui() && isfinite(a) && isfinite(b) && a >= 1 && b >= a && b < 1e9 &&
                                wreck_clock_arm((uint64_t)a, (uint64_t)b));
    return 1;
}

/* ---- Rows and status ---- */

static int lua_wreck_clock_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[300];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = wreck_clock_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_death_all_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = death_all_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_death_all_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("death_all_status", out, sizeof(out),
                      accept_ui() ? death_all_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#endif
