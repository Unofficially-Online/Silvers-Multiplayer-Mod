/* Actor all (Lua): gate.actor_rng_all(), gate.actor_rng_rows(), gate.actor_rng_row(i) and
 * gate.actor_rng_all_status() (determinism/random/actor_all.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/actor_all.md */

#ifndef X4MP_RUST_ACTOR_ALL /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* native_gate_actor_rng_all: before the load, after the boot installed the seeded agent and ship modules. */
static int actor_all_arm(void) {
    if (actor_all_armed) {
        return stats.active && agent_installed && agent_seeded && ship_installed && ship_seeded;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !world_identity_installed || !agent_installed || !agent_seeded || !ship_installed || !ship_seeded) {
        return 0;
    }
    QueryPerformanceCounter(&actor_all_qpc0);
    actor_all_tsc0 = __builtin_ia32_rdtsc();
    InterlockedExchange(&actor_all_armed, 1);
    return 1;
}
static int lua_actor_rng_all(lua_State *L) {
    p_lua_pushnumber(L, actor_all_arm());
    return 1;
}

/* ---- Rows and status ---- */

/* The scope rows: after the all-ship RNG is armed, before the first admitted frame. */
static int lua_actor_rng_rows(lua_State *L) {
    int ok = actor_all_on() && !stats.issued && GetCurrentThreadId() == ui_thread;
    if (ok && !actor_all_rows_armed) {
        actor_all_rows = 0;
        InterlockedExchange(&actor_all_rows_armed, 1);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_actor_rng_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1);
    char out[256];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = actor_all_row((uint64_t)index, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_actor_rng_all_status(lua_State *L) {
    char out[3072];
    out[0] = 0;
    int n = srow_done("actor_rng_all_status", out, sizeof(out),
                      accept_ui() ? actor_all_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/random/actor_all/rust_check.h"
#endif
#else
#include "determinism/random/actor_all/rust_lua.h"
#endif
