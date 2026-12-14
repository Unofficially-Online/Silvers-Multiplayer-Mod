/* Death (Lua): gate.death(i) and gate.death_clear(), the fixture's DEATH rows
 * (determinism/random/death.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/death.md */

#ifndef X4MP_RUST_DEATH /* the C Lua methods; Rust: rust_lua.h */
/* ---- Rows ---- */

/* i 0: the count of recorded deaths; 1..count: one death as text. */
static int lua_death(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, death_event_count);
        return 1;
    }
    if (ordinal > death_event_count) {
        p_lua_pushnil(L);
        return 1;
    }
    death_event *e = &death_events[(unsigned)ordinal - 1];
    char out[256];
    status_row row = status_begin(out, sizeof(out));
    status_uint(&row, "id", e->actor);
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "call", e->call);
    status_uint(&row, "reason", e->reason);
    status_hex64(&row, "time", e->time);
    status_hex64(&row, "rng_before", e->before);
    status_hex64(&row, "rng_after", e->after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_death_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        death_event_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* death_all_lua.h's methods (the same module), defined later in the unit: declared here, where the shell check
 * of the Rust module names every Lua method. */
static int lua_death_all(lua_State *L);
static int lua_wreck_clock(lua_State *L);
static int lua_wreck_clock_row(lua_State *L);
static int lua_death_all_row(lua_State *L);
static int lua_death_all_status(lua_State *L);
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/death/rust_check.h"
#endif
#else
#include "determinism/random/death/rust_lua.h"
#endif
