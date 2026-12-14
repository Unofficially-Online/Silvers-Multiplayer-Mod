/* Ship (Lua): gate.ship(actor), gate.actor_rng_ml() and gate.actor_rng_ml_status()
 * (determinism/random/ship.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/ship.md */

#ifndef X4MP_RUST_SHIP /* the C Lua methods; Rust: rust_lua.h */
/* ---- Rows ---- */

/* A fixture ship's Move calls and its RNG word before and after. */
static int lua_ship(lua_State *L) {
    double actor = p_lua_tonumber(L, 1);
    if (!ship_installed || GetCurrentThreadId() != ui_thread || !actor_number_is_ship(actor)) {
        p_lua_pushnil(L);
        return 1;
    }
    ship_sample *s = &ship_samples[(unsigned)actor - 1];
    char out[256];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", s->tick);
    status_u64(&row, "calls", s->calls);
    status_hex64(&row, "rng_before", s->rng_before);
    status_hex64(&row, "rng_after", s->rng_after);
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}

/* ---- Medium and large ships ---- */

/* Their Move in the all-ship scope too; after gate.actor_rng_all(). */
static int lua_actor_rng_ml(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() && ship_ml_arm());
    return 1;
}
static int lua_actor_rng_ml_status(lua_State *L) {
    char out[256];
    out[0] = 0;
    int n = srow_done("actor_rng_ml_status", out, sizeof(out),
                      accept_ui() ? ship_ml_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/ship/rust_check.h"
#endif
#else
#include "determinism/random/ship/rust_lua.h"
#endif
