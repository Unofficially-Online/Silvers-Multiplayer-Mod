/* Contact properties (Lua): gate.contact_properties(i), the body property updates of the contact
 * trace (determinism/physics/contact_properties.h, a part of contact.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/contact.md */

/* ---- Rows ---- */

/* i 0: the count of recorded updates; 1..count: one update as text. */
static int lua_contact_properties(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal ||
        ordinal > contact_properties_count) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, contact_properties_count);
        return 1;
    }
    contact_properties_event *e = &contact_properties_events[(unsigned)ordinal - 1];
    char out[768];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "ordinal", e->ordinal);
    status_uint(&row, "id", e->actor);
    for (unsigned stage = 0; stage < 2; stage++) {
        for (unsigned i = 0; i < 2; i++) {
            contact_properties_body *s = stage ? &e->after[i] : &e->before[i];
            contact_body *b = &s->body;
            status_separate(&row);
            status_append_text(&row, stage ? "after" : "before");
            status_append_uint(&row, i);
            status_append_text(&row, "=");
            if (!s->present) {
                status_append_text(&row, "none");
            } else {
                status_append_hex_digits(&row, b->body_id, 8);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, b->active_index, 8);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, b->island_index, 8);
                status_append_text(&row, ":");
                status_append_uint(&row, b->scene);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, b->layer, 4);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, b->motion_type, 2);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, s->quality, 2);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, s->group, 8);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, s->filter, 8);
                status_append_text(&row, ":");
                status_append_hex_digits(&row, b->flags, 2);
            }
        }
    }
    status_key(&row, "stack");
    for (unsigned i = 0; i < 8; i++) {
        status_append_text(&row, i ? "," : "");
        status_append_hex(&row, e->stack[i]);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
