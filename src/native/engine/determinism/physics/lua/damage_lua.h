/* Damage (Lua): gate.damage(i) and gate.damage_clear(), the shield absorption rows
 * (determinism/physics/damage.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/damage.md */

/* ---- Rows ---- */

/* i 0: the count of recorded absorptions; 1..count: one as text. */
static int lua_damage(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, damage_event_count);
        return 1;
    }
    if (ordinal > damage_event_count) {
        p_lua_pushnil(L);
        return 1;
    }
    damage_event *e = &damage_events[(unsigned)ordinal - 1];
    char out[512];
    status_row row = status_begin(out, sizeof(out));
    status_uint(&row, "id", e->actor);
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "ordinal", e->ordinal);
    status_hex64(&row, "time", e->time);
    status_hex64(&row, "amount", e->amount);
    status_hex64(&row, "absorbed", e->absorbed);
    status_int(&row, "priority", e->priority);
    status_key(&row, "before");
    status_append_hex64(&row, e->before[0]);
    status_append_text(&row, ",");
    status_append_hex64(&row, e->before[1]);
    status_key(&row, "after");
    status_append_hex64(&row, e->after[0]);
    status_append_text(&row, ",");
    status_append_hex64(&row, e->after[1]);
    status_key(&row, "stack");
    for (unsigned i = 0; i < 8; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex(&row, e->stack[i]);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
static int lua_damage_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        damage_event_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
