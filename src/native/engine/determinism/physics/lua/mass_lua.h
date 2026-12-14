/* Mass (Lua): gate.mass(i) and gate.mass_clear(), the mass rebuild rows
 * (determinism/physics/mass.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/mass.md */

/* ---- Rows ---- */

/* i 0: the count of recorded rebuilds; 1..count: one rebuild as text. */
static int lua_mass(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, mass_event_count);
        return 1;
    }
    if (ordinal > mass_event_count) {
        p_lua_pushnil(L);
        return 1;
    }
    mass_event *e = &mass_events[(unsigned)ordinal - 1];
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_uint(&row, "id", e->actor);
    status_uint(&row, "which", e->which);
    status_u64(&row, "tick", e->tick);
    status_hex_u64(&row, "source", e->source);
    status_uint(&row, "update_mass", e->update_mass);
    status_uint(&row, "activate", e->activate);
    status_hex_digits(&row, "body_id", e->id, 8);
    status_key(&row, "before");
    for (unsigned i = 0; i < 8; i++) {
        status_append_hex_digits(&row, e->before[i], 8);
    }
    status_key(&row, "after");
    for (unsigned i = 0; i < 8; i++) {
        status_append_hex_digits(&row, e->after[i], 8);
    }
    status_key(&row, "stack");
    for (unsigned i = 0; i < 8; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex(&row, e->stack[i]);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_mass_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        mass_event_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
