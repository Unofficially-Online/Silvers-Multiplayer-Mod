/* UI missions, part: rows, receipt and status. */

/* ---- Rows, receipt and status ---- */

/* "tick:op:name:id,..." since the last call (what this client captured natively); 0 when none. */
static int uimis_rows_text(char *out, size_t capacity) {
    int n = 0;
    out[0] = 0;
    while (uimis_row_tail != uimis_row_head) {
        const uimis_row *r = &uimis_rows[uimis_row_tail % UIMIS_RING];
        const char *name = r->op == UIMIS_OP_MISSION     ? uimis_exports[r->kind].name
                           : r->kind < UIMIS_CONV_KINDS  ? uimis_conv_names[r->kind]
                           : r->kind == UIMIS_C_SKIPLINE ? "DialogSkipLine"
                                                         : "RaisePlayerInteractionEvent";
        int more = snprintf(out + n, capacity - (size_t)n, "%s%llu:%u:%s:%llu", n ? "," : "",
                            (unsigned long long)r->tick, r->op, name, (unsigned long long)r->id);
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            break;
        }
        n += more;
        ++uimis_row_tail;
    }
    return n;
}
/* The receipt part: with missions the offers, with conversation the manager's state and current conversation. */
static int uimis_frame_text(char *out, size_t capacity) {
    int n = snprintf(out, capacity, "UIMIS_1:");
    if (n < 0 || (size_t)n >= capacity) {
        return 0;
    }
    if (uirep_families & UIREP_FAMILY_MISSIONS) {
        long offers = uimis_count(uimis_manager(UIMIS_MISSION_MANAGER), UIMIS_OFFERS, UIMIS_OFFER_SIZE);
        int more = snprintf(out + n, capacity - (size_t)n, "o%ld", offers);
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            return 0;
        }
        n += more;
    }
    if (uirep_families & UIREP_FAMILY_CONVERSATION) {
        int state = -1, current = 0;
        uimis_conv_state(&state, &current);
        int more = snprintf(out + n, capacity - (size_t)n, "/c%d.%d", state, current);
        if (more < 0 || (size_t)more >= capacity - (size_t)n) {
            return 0;
        }
        n += more;
    }
    return n;
}
/* What a person and the live test compare (not hashed): missions, offers, the conversation manager. */
static int uimis_state_text(char *out, size_t capacity) {
    unsigned char *m = uimis_manager(UIMIS_MISSION_MANAGER);
    int state = -1, current = 0;
    uimis_conv_state(&state, &current);
    status_row row = status_begin(out, capacity);
    status_int(&row, "missions", uimis_count(m, UIMIS_MISSIONS, UIMIS_MISSION_SIZE));
    status_int(&row, "offers", uimis_count(m, UIMIS_OFFERS, UIMIS_OFFER_SIZE));
    status_key(&row, "conversation");
    status_append_int(&row, state);
    status_append_text(&row, ".");
    status_append_int(&row, current);
    return status_end(&row);
}
/* The status row; tools parse its keys. */
static int uimis_status(char *out, size_t capacity) {
    status_row row = status_begin(out, capacity);
    status_text(&row, "ui_missions", uimis_armed ? "armed" : "off");
    status_text(&row, "why", uimis_why);
    status_hex(&row, "families", uirep_families & UIMIS_FAMILIES);
    status_key(&row, "captured");
    status_append_i64(&row, uimis_captured[UIMIS_ABORT]);
    status_append_text(&row, "/");
    status_append_i64(&row, uimis_captured[UIMIS_ACTIVE]);
    status_append_text(&row, "/");
    status_append_i64(&row, uimis_captured[UIMIS_INTERACT]);
    status_append_text(&row, "/");
    status_append_i64(&row, uimis_captured[UIMIS_BRIEFING_START]);
    status_append_text(&row, "/");
    status_append_i64(&row, uimis_captured[UIMIS_BRIEFING_STOP]);
    status_key(&row, "conversation");
    status_append_i64(&row, uimis_conv_captured[UIMIS_C_CANCEL]);
    status_append_text(&row, "/");
    status_append_i64(&row, uimis_conv_captured[UIMIS_C_UNSUSPEND]);
    status_append_text(&row, "/");
    status_append_i64(&row, uimis_conv_captured[UIMIS_C_SELECT]);
    status_append_text(&row, "/");
    status_append_i64(&row, uimis_conv_captured[UIMIS_C_BACK]);
    status_i64(&row, "applied", uimis_applied);
    status_i64(&row, "gone", uimis_gone);
    status_i64(&row, "unmapped", uimis_unmapped);
    status_i64(&row, "lost", uimis_rows_lost);
    /* native_gate_offer_monitor: the target monitor's offer clicks that travelled, or off */
    if (uimis_offer_monitor) {
        status_i64(&row, "offer_talks", uimis_offer_talks);
    } else {
        status_text(&row, "offer_talks", "off");
    }
    return status_end(&row);
}
