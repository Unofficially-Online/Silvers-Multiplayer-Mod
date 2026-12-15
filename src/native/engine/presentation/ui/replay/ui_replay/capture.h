/* UI replay, part: the capture: the local phase, refusals, this client's event queue, references. */

#ifndef X4MP_RUST_UI_REPLAY /* this part's C; Rust: src/native/rust/engine/presentation/ui/replay/ui_replay */
/* ---- Capture ---- */

static int uirep_local_phase(void) {
    if (GetCurrentThreadId() != ui_thread ||
        !(uirep_ui_depth > 0 || uirep_dispatch_depth > 0 || pres_open || render_rng_in_slot)) {
        return 0;
    }
    if (InterlockedCompareExchange(&hitn_apply_depth, 0, 0)) {
        ++hitn_apply_stock;
        return 0;
    } /* the claims' damage: the simulation's (determinism/physics/hit_native.h) */
    return 1;
}
static int uirep_capture_now(void) {
    return !InterlockedCompareExchange(&uirep_replaying, 0, 0) && !uirep_stopped && uirep_local_phase();
}
static void uirep_note_refusal_detail(const char *what, const char *why, const char *detail) {
    InterlockedIncrement64(&uirep_refused);
    if (uirep_refusal_head - uirep_refusal_tail >= UIREP_REFUSALS) {
        return;
    }
    uirep_refusal *r = &uirep_refusals[uirep_refusal_head % UIREP_REFUSALS];
    r->tick = stats.issued;
    r->what = what;
    r->why = why;
    snprintf(r->detail, sizeof(r->detail), "%s", detail ? detail : "");
    ++uirep_refusal_head;
}
static void uirep_note_refusal(const char *what, const char *why) {
    uirep_note_refusal_detail(what, why, NULL);
}
static void uirep_guard_refuse(unsigned slot) {
    InterlockedIncrement64(&uirep_guard_refused);
    uirep_note_refusal(uirep_hooks[slot].name, "not_replayed_yet");
}
static const char *uirep_op_name(unsigned op) {
    switch (op) {
        case UIREP_OP_ACTIVITY_START:
            return "activity_start";
        case UIREP_OP_ACTIVITY_STOP:
            return "activity_stop";
        case UIREP_OP_TARGET_SET:
            return "target_set";
        case UIREP_OP_TARGET_CLEAR:
            return "target_clear";
        case UIREP_OP_CALL:
            return "call";
        case UIREP_OP_ORDERS_CLEAR:
            return "orders_clear";
        case UIREP_OP_ORDERS_CLEAR2:
            return "orders_clear2";
        case UIREP_OP_LUA_CALL:
            return "lua_call";
        case UIREP_OP_QUEUE:
            return "queue";
        case UIREP_OP_QUEUE_PARAM:
            return "queue_param";
        case UIREP_OP_QUEUE_LIST:
            return "queue_list_param";
        case UIREP_OP_LUA_GLOBAL:
            return "lua_global";
        case UIREP_OP_MISSION:
            return "mission";
        case UIREP_OP_CONVERSATION:
            return "conversation";
        case UIPEV_OP:
            return "plan_event";
        case UICS_OP:
            return "compslot";
        case UITRADE_OP_LUA:
            return "trade_lua";
        case UITRADE_OP_FFI:
            return "trade_ffi";
        case UIINV_OP_CLICK:
            return "inventory_click";
        case UIFAC_OP_PART:
            return "faction_part";
        case UIBULK_OP_PART:
            return "bulk_part";
        default:
            return "?";
    }
}
/* One event of this client's slot, in call order. 0 = refused, nothing ran. */
static int uirep_push(unsigned op, const unsigned char *data, unsigned length) {
    const char *why = NULL;
    uibuild_before_push(op);
    if (!uirep_armed || !pstk_capturing) {
        why = "not_capturing";
    } else if (length > UIREP_EVENT_FIT) {
        why = "too_long";
    } else if (!pstk_capture_start || stats.issued < pstk_capture_start || stats.issued > pilot_stop) {
        why = "not_live";
    }
    if (!why) { /* a selection's order held for its batch (presentation/ui/menus/ui_bulk.h) */
        const int held = uibulk_hold_push(op, data, length);
        if (held > 0) {
            InterlockedIncrement64(&uirep_captured);
            return 1;
        }
        if (held < 0) {
            why = "bulk_full";
        }
    }
    if (!why && uirep_queue_count >= UIREP_QUEUE) {
        why = "queue_full";
    }
    if (why) {
        uirep_note_refusal(uirep_op_name(op), why);
        return 0;
    }
    uirep_event *e = &uirep_queue[(uirep_queue_head + uirep_queue_count) % UIREP_QUEUE];
    e->op = (unsigned char)op;
    e->length = (unsigned char)length;
    memcpy(e->data, data, length);
    ++uirep_queue_count;
    InterlockedIncrement64(&uirep_captured);
    return 1;
}
static uint32_t uirep_check_of(uint64_t runtime) {
    uint64_t portable = uirep_fn.portable ? uirep_fn.portable(runtime) : 0;
    return portable ? (uint32_t)lockstep_mix(portable) | 1u : 0u;
}
static void uirep_put_ref(unsigned char *out, uint64_t runtime) {
    uint32_t check = uirep_check_of(runtime);
    for (unsigned i = 0; i < 8; i++) {
        out[i] = (unsigned char)(runtime >> (8 * i));
    }
    for (unsigned i = 0; i < 4; i++) {
        out[8 + i] = (unsigned char)(check >> (8 * i));
    }
}
static uint64_t uirep_get_ref(const unsigned char *in, uint32_t *check) {
    uint64_t runtime = 0;
    uint32_t c = 0;
    for (unsigned i = 0; i < 8; i++) {
        runtime |= (uint64_t)in[i] << (8 * i);
    }
    for (unsigned i = 0; i < 4; i++) {
        c |= (uint32_t)in[8 + i] << (8 * i);
    }
    *check = c;
    return runtime;
}
#endif /* X4MP_RUST_UI_REPLAY */
