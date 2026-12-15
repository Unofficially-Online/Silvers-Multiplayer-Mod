/* Tick rate (Lua): the gate.tick_dynamic, tick_test_load, tick_dynamic_status and tick_now methods.
 * The probe uses them to arm the dynamic step rate and to read the current rate every tick.
 * Turn on: native_gate_tick_dynamic = '20:60' (session default), after gate.tick_rate and before gate.start.
 * Limits: Windows gate only; refused with peer links or wire crypto, as the relay refuses them.
 * History: docs/native/history/tick_rate.md */

#ifndef X4MP_RUST_TICK_RATE /* the C Lua methods; Rust: rust_lua.h */
/* Entry points (Lua methods; the probe on the UI thread).
 *   gate.tick_dynamic(min, max)          before gate.start or gate.boot; after a UI reload the same only
 *   gate.tick_test_load(ms, from, to)    test only (native_gate_tick_test_load), before the start
 *   gate.tick_dynamic_status()           the TICK_DYNAMIC row (trate_status)
 *   gate.tick_now()                      every probe tick: rate, switches, newest epoch, session clock */

/* ---- Arming ---- */

static int lua_tick_dynamic(lua_State *L) {
    const double lo = p_lua_tonumber(L, 1), hi = p_lua_tonumber(L, 2);
    int ok = isfinite(lo) && isfinite(hi) && !peer_on() && !wcg.armed && trate_configure(lo, hi, used);
    if (ok) {
        trate_write_dt = trate_dt_write;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_tick_test_load(lua_State *L) {
    p_lua_pushnumber(L, trate_armed && trate_test_configure(p_lua_tonumber(L, 1), p_lua_tonumber(L, 2),
                                                            p_lua_tonumber(L, 3), used));
    return 1;
}

/* ---- Reading ---- */

static int lua_tick_dynamic_status(lua_State *L) {
    char out[512];
    int n = trate_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* The session clock is in millionths of a start-rate step: the same on every client at a step. */
static int lua_tick_now(lua_State *L) {
    p_lua_pushnumber(L, gate_tick_hz);
    p_lua_pushnumber(L, (double)trate_switches);
    p_lua_pushnumber(L, (double)trate_epoch);
    p_lua_pushnumber(L, (double)trate_units);
    return 4;
}
/* Apply native_gate_pace_debt to local step deadlines in [from, to). A range of 0, 0 disables it. */
static int lua_pace_debt(lua_State *L) {
    const double a = p_lua_tonumber(L, 1), b = p_lua_tonumber(L, 2);
    int ok = isfinite(a) && isfinite(b) && a >= 0 && b >= a && b <= 1e15 && a == floor(a) && b == floor(b);
    if (ok) {
        gate_pace_debt_from = (uint64_t)a;
        gate_pace_debt_to = (uint64_t)b;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_pace_status(lua_State *L) {
    char out[512];
    int n = pace_status(out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "core/tick_rate/rust_check.h"
#endif
#else
#include "core/tick_rate/rust_lua.h"
#endif
