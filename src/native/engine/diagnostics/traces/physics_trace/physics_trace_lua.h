/* Physics trace, Lua surface: gate.physics_trace(rows) arms it, three more calls add child, later-start and
 * saved-body rows; gate.physics_trace_status() and gate.physics_trace_row(kind, i, final) read it.
 * Turn on: native_gate_physics_trace = N (diagnostic, off). Needs native_gate_world_identities.
 * Module: diagnostics/traces/physics_trace.h. History: docs/native/history/physics_trace.md */

#ifndef X4MP_RUST_PHYSICS_TRACE /* the C Lua methods; Rust: rust_lua.h */
/* ---- Arming ---- */

/* physics_trace(rows): rows = the last tick with body/contact rows (0: step rows only). */
static int lua_physics_trace(lua_State *L) {
    double rows = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(rows) && rows >= 0 && rows <= PTRACE_ROW_TICKS_MAX && floor(rows) == rows &&
                                ptrace_arm((unsigned)rows));
    return 1;
}
/* physics_trace_children(ticks[, from]): PHYSICS_CHILD rows for ticks from..ticks (from 1 when absent;
 * after physics_trace). */
static int lua_physics_trace_children(lua_State *L) {
    double ticks = p_lua_tonumber(L, 1), from = p_lua_tonumber(L, 2);
    if (from == 0) {
        from = 1; /* absent: 1 */
    }
    p_lua_pushnumber(L, isfinite(ticks) && ticks >= 1 && ticks <= PTRACE_CHILD_TICKS_MAX &&
                                floor(ticks) == ticks && isfinite(from) && from >= 1 && from <= ticks &&
                                floor(from) == from && ptrace_children_arm((unsigned)ticks, (unsigned)from));
    return 1;
}
/* physics_trace_from(from): body and contact rows only from tick `from` on (after physics_trace with
 * rows >= from). */
static int lua_physics_trace_from(lua_State *L) {
    double from = p_lua_tonumber(L, 1);
    p_lua_pushnumber(L, isfinite(from) && from >= 1 && from <= PTRACE_ROW_TICKS_MAX && floor(from) == from &&
                                ptrace_from_arm((unsigned)from));
    return 1;
}
/* physics_trace_saved(): PHYSICS_BODY rows for saved bodies too (after physics_trace with rows >= 1). */
static int lua_physics_trace_saved(lua_State *L) {
    p_lua_pushnumber(L, ptrace_saved_arm());
    return 1;
}

/* ---- Status and rows ---- */

static int lua_physics_trace_status(lua_State *L) {
    char out[2048];
    out[0] = 0;
    int n = srow_done("physics_trace_status", out, sizeof(out),
                      accept_ui() ? ptrace_status(out, sizeof(out)) : 0);
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* physics_trace_row(kind, index, final): kind 0 step, 1 body, 2 contact, 3 child; body,
 * contact and child rows of the current tick only with final (at stop). */
static int lua_physics_trace_row(lua_State *L) {
    double kind = p_lua_tonumber(L, 1), index = p_lua_tonumber(L, 2), final = p_lua_tonumber(L, 3);
    char out[1024];
    int n = 0;
    if (accept_ui() && isfinite(kind) && kind >= 0 && kind <= 3 && floor(kind) == kind && isfinite(index) &&
        index >= 0 && index < 9007199254740992.0 && floor(index) == index) {
        n = ptrace_row((unsigned)kind, (uint64_t)index, final == 1, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
#ifdef X4MP_RUST_SHELL_CHECK
#include "diagnostics/traces/physics_trace/rust_check.h"
#endif
#else
#include "diagnostics/traces/physics_trace/rust_lua.h"
#endif
