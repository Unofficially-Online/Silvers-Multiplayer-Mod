/* Own solver Lua calls: arming, rows and replay data of the own-ship solver measurement (own_solver.h).
 * gate.own_solver('observe' | 'present' | 'both') arms it after gate.own_predict; gate.own_solver_near(N)
 * adds up to N ships X4 flies (near_solver.h); _frame, _delta, _dump and _status hand out its rows.
 * gate.own_solver_draw(0 | 1 | -1) turns this client's drawing with it off or on, or asks.
 * Turn on: native_gate_own_solver (diagnostic, off by default). Included late: it needs the Lua API.
 * History: docs/native/history/own_solver.md */

#ifndef X4MP_RUST_OWN_SOLVER /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (Lua, UI thread; tools/dev/native_gate_probe.lua calls them).
 *   gate.own_solver(mode)          at setup, after gate.own_predict: 1, or 0 and the stage that refused
 *                                  (an identical rerun after a loading-screen UI reload succeeds)
 *   gate.own_solver_near(N)        after it, with native_gate_own_solver_near: 1, or 0 and why
 *   gate.own_solver_frame(tick)    step slot 6, after gate.own_predict_frame: this step's row or nil
 *   gate.own_solver_delta(tick)    with native_gate_own_solver_state: what an offline replay needs, or nil
 *   gate.own_solver_dump(part)     with native_gate_own_solver_state: part 0..49 of the solver, or nil
 *   gate.own_solver_draw(0|1|-1)   any time while armed to draw: 1 with it, 0 without, nil when not armed
 *   gate.own_solver_status()       the own_solver_status row, the near solver's fields appended */

/* Switches: native_gate_own_solver, native_gate_own_solver_near, native_gate_own_solver_state (own_solver.h).
 * Status: own_solver_status. */

/* ---- Lua numbers ---- */

/* A whole number below limit; ticks are passed below 2^53, the largest Lua holds exactly. */
static int osolv_lua_whole(double v, double limit) {
    return isfinite(v) && floor(v) == v && v >= 0 && v < limit;
}

/* ---- Arming ---- */

static int lua_own_solver(lua_State *L) {
    size_t length = 0;
    const char *mode = p_lua_tolstring(L, 1, &length);
    const int both = mode && !strcmp(mode, "both"), draws = both || (mode && !strcmp(mode, "present")),
              checks = both || (mode && !strcmp(mode, "observe"));
    const int ok = accept_ui() && osolv_arm(draws, checks);
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, osolv_stage, strlen(osolv_stage));
    return 2;
}
static int lua_own_solver_near(lua_State *L) {
    const double count = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && osolv_lua_whole(count, NSOLV_SHIPS + 1.0) && nsolv_arm((unsigned)count);
    p_lua_pushnumber(L, ok);
    if (ok) {
        return 1;
    }
    p_lua_pushlstring(L, nsolv_stage, strlen(nsolv_stage));
    return 2;
}

/* ---- Drawing switch ---- */

/* 0: this client draws with the predictor's own models instead; -1 only asks. */
static int lua_own_solver_draw(lua_State *L) {
    const double on = p_lua_tonumber(L, 1);
    if (!osolv_armed || !osolv_draws || osolv_failed) {
        p_lua_pushnil(L);
        return 1;
    }
    if (on == 0 || on == 1) {
        osolv_off = on == 0;
    }
    p_lua_pushnumber(L, !osolv_off);
    return 1;
}

/* ---- Rows ---- */

static int lua_own_solver_frame(lua_State *L) {
    const double tick = p_lua_tonumber(L, 1);
    char out[7168];
    int n = 0;
    if (accept_ui() && stats.active && boot_phase == 3 && osolv_lua_whole(tick, 9007199254740992.0)) {
        n = osolv_frame((uint64_t)tick, out, 2048u);
    }
    if (n > 0) {
        const int m = nsolv_frame((uint64_t)tick, out + n, sizeof(out) - (size_t)n);
        if (m > 0) {
            n += m;
        }
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_own_solver_delta(lua_State *L) {
    static char out[OSOLV_DELTAS * 24u + 256u];
    const double tick = p_lua_tonumber(L, 1);
    const int n = accept_ui() && osolv_lua_whole(tick, 9007199254740992.0)
                          ? osolv_delta_text((uint64_t)tick, out, sizeof(out))
                          : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_own_solver_dump(lua_State *L) {
    static char out[OSOLV_PART * 2u + 256u];
    const double part = p_lua_tonumber(L, 1);
    const int n = accept_ui() && osolv_lua_whole(part, 64.0)
                          ? osolv_dump_text((unsigned)part, out, sizeof(out))
                          : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}

/* ---- Status ---- */

static int lua_own_solver_status(lua_State *L) {
    char out[4096];
    out[0] = 0;
    int n = accept_ui() ? osolv_status(out, 3584u) : 0;
    if (n > 0 && nsolv_installed) {
        n += nsolv_status(out + n, sizeof(out) - (size_t)n);
    }
    n = srow_done("own_solver_status", out, sizeof(out), n);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/flight/own_solver/rust_check.h"
#endif
#else
#include "determinism/flight/own_solver/rust_lua.h"
#endif
