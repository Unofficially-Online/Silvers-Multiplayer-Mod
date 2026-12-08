/* Creation trace, Lua surface: gate.creation_trace_config(manifest) arms it, gate.creation_trace_status()
 * reads the status row, gate.creation_trace_row(i, part) one part of record i.
 * Turn on: native_gate_creation_trace_schema = 2 (diagnostic, off).
 * Module: diagnostics/traces/creation_trace.h. History: docs/native/history/creation_trace.md */

/* ---- Arming ---- */

/* A manifest refused while the session runs stops it (75). */
static int lua_creation_trace_config(lua_State *L) {
    size_t length = 0;
    const char *manifest = p_lua_tolstring(L, 1, &length);
    int ok = GetCurrentThreadId() == ui_thread && creation_configure(manifest, length);
    if (!ok && stats.active) {
        finish(75);
    }
    p_lua_pushnumber(L, ok);
    return 1;
}

/* ---- Status and rows ---- */

static int lua_creation_trace_status(lua_State *L) {
    char out[1536];
    int n = accept_ui() ? creation_status(out, sizeof(out)) : 0;
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
static int lua_creation_trace_row(lua_State *L) {
    double index = p_lua_tonumber(L, 1), part = p_lua_tonumber(L, 2);
    char out[1536];
    int n = 0;
    if (accept_ui() && isfinite(index) && index >= 1 && index <= CREATION_CAPACITY && floor(index) == index &&
        isfinite(part) && part >= 0 && part < CREATION_PARTS && floor(part) == part) {
        n = creation_row((unsigned)index - 1, (unsigned)part, out, sizeof(out));
    }
    if (n) {
        p_lua_pushlstring(L, out, (size_t)n);
    } else {
        p_lua_pushnil(L);
    }
    return 1;
}
