/* Contact (Lua): gate.contact(i), gate.contact_clear() and gate.contact_order(i), the contact
 * trace's rows (determinism/physics/contact.h).
 * core/gate.c includes this file at the place these functions had in the unit.
 * History: docs/native/history/contact.md */

/* ---- Rows ---- */

/* i 0: the count of recorded contacts; 1..count: one contact as text. */
static int lua_contact(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 0 || floor(ordinal) != ordinal) {
        p_lua_pushnil(L);
        return 1;
    }
    if (ordinal == 0) {
        p_lua_pushnumber(L, contact_event_count);
        return 1;
    }
    if (ordinal > contact_event_count) {
        p_lua_pushnil(L);
        return 1;
    }
    contact_event *e = &contact_events[(unsigned)ordinal - 1];
    char out[8192];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "ordinal", e->ordinal);
    status_uint(&row, "added", e->added);
    status_uint(&row, "count", e->count);
    status_key(&row, "subshape");
    status_append_hex_digits(&row, e->subshape[0], 8);
    status_append_text(&row, ",");
    status_append_hex_digits(&row, e->subshape[1], 8);
    status_key(&row, "base");
    for (unsigned i = 0; i < 3; i++) {
        status_append_hex_digits(&row, e->base[i], 8);
    }
    status_key(&row, "normal");
    for (unsigned i = 0; i < 3; i++) {
        status_append_hex_digits(&row, e->normal[i], 8);
    }
    status_hex_digits(&row, "depth", e->depth, 8);
    for (unsigned j = 0; j < 2; j++) {
        contact_body *b = &e->bodies[j];
        status_key_indexed(&row, "shape_due", j);
        status_append_hex64(&row, b->shape_due);
        status_key_indexed(&row, "record", j);
        status_append_uint(&row, b->record_kind);
        status_key_indexed(&row, "body", j);
        status_append_uint(&row, b->actor);
        status_append_text(&row, ":");
        status_append_hex_digits(&row, b->body_id, 8);
        status_append_text(&row, ":");
        status_append_hex_u64(&row, b->component_id);
        status_append_text(&row, ":");
        status_append_hex_u64(&row, b->component_type);
        status_append_text(&row, ":");
        status_append_hex_u64(&row, b->shape_type);
        status_append_text(&row, ":");
        for (unsigned i = 0; i < 8; i++) {
            if (i != 3) {
                status_append_hex_digits(&row, b->pose[i], 8);
            }
        }
        status_append_text(&row, ":");
        for (unsigned i = 0; i < 8; i++) {
            if (i != 3 && i != 7) {
                status_append_hex_digits(&row, b->velocity[i], 8);
            }
        }
        status_key_indexed(&row, "points", j);
        for (unsigned point = 0; point < e->count; point++) {
            for (unsigned k = 0; k < 3; k++) {
                status_append_hex_digits(&row, e->points[j][point][k], 8);
            }
        }
        status_key_indexed(&row, "settings", j);
        for (unsigned i = 0; i < 6; i++) {
            status_append_hex_digits(&row, e->settings[j][i], 8);
        }
        status_append_text(&row, ":");
        status_append_hex_digits(&row, ((unsigned char *)e->settings[j])[0x18], 2);
        status_append_text(&row, ":");
        for (unsigned i = 8; i < 15; i++) {
            if (i != 11) {
                status_append_hex_digits(&row, e->settings[j][i], 8);
            }
        }
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
/* The property rows (contact_properties.h) go with the contact rows. */
static int lua_contact_clear(lua_State *L) {
    int ok = GetCurrentThreadId() == ui_thread;
    if (ok) {
        contact_event_count = 0;
        contact_properties_count = 0;
    }
    p_lua_pushnumber(L, ok);
    return 1;
}
/* The process-local active and island indices, which explain the traversal order.
 * They are a row of their own, so the contact rows stay comparable between PCs. */
static int lua_contact_order(lua_State *L) {
    double ordinal = p_lua_tonumber(L, 1);
    if (GetCurrentThreadId() != ui_thread || !isfinite(ordinal) || ordinal < 1 || floor(ordinal) != ordinal ||
        ordinal > contact_event_count) {
        p_lua_pushnil(L);
        return 1;
    }
    contact_event *e = &contact_events[(unsigned)ordinal - 1];
    char out[256];
    status_row row = status_begin(out, sizeof(out));
    status_u64(&row, "tick", e->tick);
    status_u64(&row, "ordinal", e->ordinal);
    for (unsigned i = 0; i < 2; i++) {
        contact_body *b = &e->bodies[i];
        status_key_indexed(&row, "body", i);
        status_append_hex_digits(&row, b->active_index, 8);
        status_append_text(&row, ":");
        status_append_hex_digits(&row, b->island_index, 8);
        status_append_text(&row, ":");
        status_append_uint(&row, b->scene);
        status_append_text(&row, ":");
        status_append_hex_digits(&row, b->layer, 4);
        status_append_text(&row, ":");
        status_append_hex_digits(&row, b->body_type, 2);
        status_append_text(&row, ":");
        status_append_hex_digits(&row, b->broadphase_layer, 2);
        status_append_text(&row, ":");
        status_append_hex_digits(&row, b->motion_type, 2);
        status_append_text(&row, ":");
        status_append_hex_digits(&row, b->flags, 2);
    }
    p_lua_pushlstring(L, out, (size_t)status_length(&row));
    return 1;
}
