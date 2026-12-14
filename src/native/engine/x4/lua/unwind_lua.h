/* Unwind, Lua: the script-facing functions of x4/unwind.h: gate.unwind_status, _row, _compare, _fast, _audit.
 * Moved out of core/gate.c unchanged; core/gate.c includes this file at their place in the unit. */
#ifndef X4MP_RUST_UNWIND /* the C Lua methods; Rust: rust_lua.h */
/* Stack walks through the stub pages (x4/unwind.h). gate.unwind_status(): the walker's counts and the entries;
 * gate.unwind_row(i): entry i (from 0) or nil; gate.unwind_compare(): native_gate_unwind_compare, every stack test also
 * decided on RtlCaptureStackBackTrace's walk (1); gate.unwind_audit(): native_gate_unwind_audit, the executable private
 * regions now (their number); gate.unwind_audit_row(i): row i (from 0) of them, nil past the last. */
static int lua_unwind_status(lua_State *L) {
    char out[512];
    out[0] = 0;
    int n = srow_done("unwind_status", out, sizeof(out), accept_ui() ? unwind_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_unwind_row(lua_State *L) {
    const double index = p_lua_tonumber(L, 1);
    static char out[1024];
    const int n = accept_ui() && isfinite(index) && index >= 0 && floor(index) == index
                          ? unwind_row((unsigned)index, out, sizeof(out))
                          : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_unwind_compare(lua_State *L) {
    if (!accept_ui()) {
        p_lua_pushnumber(L, 0);
        return 1;
    }
    InterlockedExchange(&unwind_compare_on, 1);
    p_lua_pushnumber(L, 1);
    return 1;
}
/* gate.unwind_fast(n): the kept unwinds (x4/unwind.h): 0 off (every frame by the full unwind), 1 on with every 256th
 * walk compared (the gate's own value), 2 every walk compared (native_gate_unwind_fast='verify'). 1 taken. */
static int lua_unwind_fast(lua_State *L) {
    const double n = p_lua_tonumber(L, 1);
    const int ok = accept_ui() && (n == 0 || n == 1 || n == 2);
    if (ok) {
        InterlockedExchange(&unwind_fast_mode, (LONG)n);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_unwind_audit(lua_State *L) {
    p_lua_pushnumber(L, accept_ui() ? unwind_audit_scan() : 0);
    return 1;
}
static int lua_unwind_audit_row(lua_State *L) {
    const double index = p_lua_tonumber(L, 1);
    static char out[1024];
    const int n = accept_ui() && isfinite(index) && index >= 0 && floor(index) == index
                          ? unwind_audit_row((unsigned)index, out, sizeof(out))
                          : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "x4/unwind/rust_check.h"
#endif
#else
#include "x4/unwind/rust_lua.h"
#endif
