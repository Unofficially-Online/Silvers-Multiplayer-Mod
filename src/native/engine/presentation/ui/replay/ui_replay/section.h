/* UI replay, part: the section: event and section rules, take, stage. */

/* ---- The section ---- */

static int uimis_event_ok(unsigned slot, unsigned op, const unsigned char *data, unsigned n,
                          const char **why); /* players/missions/ui_missions.h */
#ifndef X4MP_RUST_UI_REPLAY /* this part's C; Rust: src/native/rust/engine/presentation/ui/replay/ui_replay */
static int uirep_event_ok(unsigned slot, unsigned op, const unsigned char *data, unsigned n,
                          const char **why) {
    switch (op) {
        case UIREP_OP_ACTIVITY_START:
        case UIREP_OP_ACTIVITY_STOP:
            if (!(uirep_families & UIREP_FAMILY_TRAVEL) || n != 2 || data[1] > 1 ||
                !uirep_activity_valid(slot, data[0], op == UIREP_OP_ACTIVITY_STOP)) {
                *why = "ui_activity";
                return 0;
            }
            return 1;
        case UIREP_OP_TARGET_SET:
            if (!(uirep_families & UIREP_FAMILY_TARGET) || n != UIREP_REF + 1 + UIREP_OFFSET ||
                data[UIREP_REF] > 1) {
                *why = "ui_target";
                return 0;
            }
            return 1;
        case UIREP_OP_TARGET_CLEAR:
            if (!(uirep_families & UIREP_FAMILY_TARGET) || n != UIREP_REF) {
                *why = "ui_target";
                return 0;
            }
            return 1;
        case UIREP_OP_ORDERS_CLEAR:
            if (!(uirep_families & UIREP_FAMILY_ORDERS) || n != UIREP_REF) {
                *why = "ui_orders";
                return 0;
            }
            return 1;
        case UIREP_OP_ORDERS_CLEAR2:
            if (!(uirep_families & UIREP_FAMILY_ORDERS) || n != UIREP_REF + 1 || data[UIREP_REF] > 3) {
                *why = "ui_orders";
                return 0;
            }
            return 1;
        case UIREP_OP_LUA_CALL:
            if (!(uirep_families & UIREP_FAMILY_ORDERS) || !n) {
                *why = "ui_orders";
                return 0;
            }
            return 1;
        case UIREP_OP_QUEUE:
            if (!(uirep_families & UIREP_FAMILY_QUEUE) || !n || uirep_queue_length(data, n) != n) {
                *why = "ui_queue";
                return 0;
            }
            return 1;
        case UIREP_OP_QUEUE_PARAM:
        case UIREP_OP_QUEUE_LIST:
            if (!(uirep_families & UIREP_FAMILY_QUEUE) || !n) {
                *why = "ui_queue";
                return 0;
            }
            return 1;
        case UIREP_OP_LUA_GLOBAL: /* slot 1 only: MD's player.entity is slot 1's player */
            if (!(uirep_families & UIREP_FAMILY_EVENTS) || (slot != 1 && !mpp_armed) || n < 2 || !data[0] ||
                data[0] > UIREP_LUA_GLOBALS) {
                *why = "ui_events";
                return 0;
            }
            return 1;
        case UIPEV_OP:
            return uipev_event_ok(slot, data, n, why);
        case UICS_OP:
            return uics_event_ok(slot, op, data, n, why); /* presentation/ui/menus/ui_compslot.h */
        case UITRADE_OP_LUA:
        case UITRADE_OP_FFI:
            return uitrade_event_ok(slot, op, data, n, why);
        case UIINV_OP_CLICK:
            if (!(uirep_families & UIREP_FAMILY_INVENTORY) || (slot != 1 && !mpp_armed) || n < 2 ||
                !data[0] || data[0] > UIINV_KINDS) {
                *why = "ui_inventory";
                return 0;
            }
            return 1;
        case UIREP_OP_CALL: {
            const uirep_call_spec *c = n && data[0] < UIREP_HOOKS ? uirep_spec_of(data[0]) : NULL;
            if (!c || !(uirep_families & uirep_hooks[data[0]].family) || uirep_call_length(c, data, n) != n) {
                *why = "ui_call";
                return 0;
            }
            return 1;
        }
        case UIBUILD_OP_PART:
            return uibuild_event_ok(slot, op, data, n, why);
        case UIBULK_OP_PART:
            return uibulk_event_ok(slot, data, n, why); /* presentation/ui/menus/ui_bulk.h */
        case UIFAC_OP_PART:
            return uifac_event_ok(slot, op, data, n, why); /* players/factions/ui_faction.h */
        case UIREP_OP_MISSION:
        case UIREP_OP_CONVERSATION:
            return uimis_event_ok(slot, op, data, n, why); /* players/missions/ui_missions.h */
        default:
            *why = "ui_op";
            return 0;
    }
}
/* A whole section as the wire carries it; on the wire every byte is accounted for. */
static int uirep_section_ok(unsigned slot, const unsigned char *b, unsigned n, uint16_t *capture16,
                            const char **why) {
    if (n < UIREP_HEAD + 2 || n > UIREP_SECTION_MAX || b[0] != UIREP_VERSION) {
        *why = "ui_section";
        return 0;
    }
    unsigned count = b[3], at = UIREP_HEAD;
    if (!count || count > UIREP_EVENTS_MAX) {
        *why = "ui_section";
        return 0;
    }
    for (unsigned i = 0; i < count; i++) {
        if (n - at < 2) {
            *why = "ui_section";
            return 0;
        }
        unsigned op = b[at], length = b[at + 1];
        at += 2;
        if (length > n - at || length > UIREP_EVENT_MAX) {
            *why = "ui_section";
            return 0;
        }
        if (!uirep_event_ok(slot, op, b + at, length, why)) {
            return 0;
        }
        at += length;
    }
    if (at != n) {
        *why = "ui_section";
        return 0;
    }
    *capture16 = (uint16_t)(b[1] | b[2] << 8);
    return 1;
}
/* This tick's section of the queued events that fit (Lua, the mux's proposal): 0 = nothing this tick. */
static unsigned uirep_take(uint64_t tick, unsigned budget, unsigned char *out) {
    if (budget > UIREP_SECTION_MAX) {
        budget = UIREP_SECTION_MAX;
    }
    uibulk_take_check(tick); /* a hold nobody closed goes out as it is */
    if (!uirep_queue_count) {
        return 0;
    }
    if (!pilot_slot_present(stats.slot, tick)) {
        InterlockedIncrement64(&uirep_waits);
        return 0;
    } /* absent (hot join): queued until H */
    unsigned at = UIREP_HEAD, count = 0;
    /* An event at the head that no tick has room for (see UIREP_EVENT_FIT; the push refuses them) is given
     * up, with a refusal row, instead of holding everything behind it for good. */
    while (uirep_queue_count && uirep_queue[uirep_queue_head].length > UIREP_EVENT_FIT) {
        uirep_note_refusal(uirep_op_name(uirep_queue[uirep_queue_head].op), "never_fits");
        uirep_queue_head = (uirep_queue_head + 1u) % UIREP_QUEUE;
        --uirep_queue_count;
    }
    if (!uirep_queue_count) {
        return 0;
    }
    while (count < uirep_queue_count && count < UIREP_EVENTS_MAX) {
        const uirep_event *e = &uirep_queue[(uirep_queue_head + count) % UIREP_QUEUE];
        if (at + 2u + e->length > budget) {
            break;
        }
        out[at] = e->op;
        out[at + 1] = e->length;
        memcpy(out + at + 2, e->data, e->length);
        at += 2u + e->length;
        ++count;
    }
    if (!count) {
        InterlockedIncrement64(&uirep_waits);
        return 0;
    }
    out[0] = UIREP_VERSION;
    out[1] = (unsigned char)tick;
    out[2] = (unsigned char)(tick >> 8);
    out[3] = (unsigned char)count;
    uirep_queue_head = (uirep_queue_head + count) % UIREP_QUEUE;
    uirep_queue_count -= count;
    InterlockedExchangeAdd64(&uirep_taken, (LONG64)count);
    return at;
}
/* Staging from the wire (every client): one apply tick, still ahead of every pass. */
static int uirep_stage(unsigned slot, const unsigned char *bytes, unsigned length, uint64_t now,
                       const char **why) {
    uint16_t capture16 = 0;
    if (slot < 1 || slot > PILOT_SLOTS || !(pstk_slot_mask >> (slot - 1) & 1u)) {
        *why = "ui_slot";
        return 0;
    }
    if (!uirep_section_ok(slot, bytes, length, &capture16, why)) {
        return 0;
    }
    uint64_t back = (uint16_t)(now - capture16);
    if (back > now) {
        *why = "ui_tick";
        return 0;
    }
    uint64_t capture = now - back, apply = capture + pilot_delay;
    if (pilot_early && capture &&
        apply ==
                now) { /* players/input/pilot_early.h staged it at the step's start: same bytes, or refused */
        const uirep_staged *done = &uirep_ring[slot - 1][apply % UIREP_RING];
        if (done->tick == apply && done->length == length && !memcmp(done->bytes, bytes, length)) {
            return 1;
        }
        *why = "ui_early";
        return 0;
    }
    if (!capture || capture < pstk_capture_start || apply <= now || apply >= now + UIREP_RING) {
        *why = "ui_late";
        return 0;
    }
    if (!pilot_slot_present(slot, capture)) {
        *why = "ui_absent";
        return 0;
    } /* a stand-in row carries none (hot join) */
    uirep_staged *e = &uirep_ring[slot - 1][apply % UIREP_RING];
    if (e->present && e->tick == apply) {
        if (e->length == length && !memcmp(e->bytes, bytes, length)) {
            return 1;
        }
        *why = "ui_conflict";
        return 0;
    }
    if (e->present && e->tick > now) {
        *why = "ui_ring";
        return 0;
    }
    memset(e, 0, sizeof(*e));
    e->tick = apply;
    e->length = length;
    memcpy(e->bytes, bytes, length);
    e->present = 1;
    InterlockedIncrement64(&uirep_staged_count);
    return 1;
}
#endif /* X4MP_RUST_UI_REPLAY */
