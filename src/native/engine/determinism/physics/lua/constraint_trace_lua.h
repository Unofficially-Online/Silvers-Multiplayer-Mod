/* Constraint trace (Lua): gate.constraint_diag(), gate.constraint(i), gate.constraint_clear() and
 * gate.constraint_status() (determinism/physics/constraint_trace.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/constraint_trace.md */

/* ---- Arming ---- */

/* The CONSTRAINT rows of the fixture's contact constraints, on island order's stub; 1 armed, 0 refused. */
static int lua_constraint_diag(lua_State *L) {
    p_lua_pushnumber(L, iorder_trace_arm());
    return 1;
}

/* ---- Rows and status ---- */

/* i 0: the count of rows held; 1..: a row's text. */
static int lua_constraint(lua_State *L) {
    const double index = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(index) || index < 0 || floor(index) != index) {
        p_lua_pushnil(L);
        return 1;
    }
    if (index == 0) {
        p_lua_pushnumber(L, ctrace_rows_held());
        return 1;
    }
    static char out[8192];
    const int n = ctrace_row_text((uint64_t)index, out, sizeof(out));
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
/* Between ticks. */
static int lua_constraint_clear(lua_State *L) {
    const int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        ctrace_clear();
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
static int lua_constraint_status(lua_State *L) {
    char out[200];
    const int n = accept_ui() ? ctrace_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
