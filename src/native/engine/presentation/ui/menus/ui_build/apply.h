/* UI build, part: the apply: a batch's parts reassembled and checked, then its records run one
 * by one, their answers folded into the receipt. */

/* ---- Apply: reassembly, then the records one by one ---- */

/* A whole batch, walked without running anything (version, count, every record whole): 0 = malformed
 * (stop). */
static int uibuild_batch_ok(uibuild_rx *x, const char **why) {
    if (x->length < UIBUILD_HEAD || x->buf[0] != UIBUILD_VERSION || !x->buf[1] ||
        x->buf[1] > UIBUILD_RECORDS_MAX) {
        *why = "ui_build_batch";
        return 0;
    }
    unsigned at = UIBUILD_HEAD;
    x->strings = 0;
    x->pool_length = 0;
    for (unsigned record = 0; record < x->buf[1]; record++) {
        if (x->length - at < UIBUILD_RECORD_HEAD) {
            *why = "ui_build_batch";
            return 0;
        }
        unsigned kind = x->buf[at], id = x->buf[at + 1], flags = x->buf[at + 2],
                 length = x->buf[at + 3] | x->buf[at + 4] << 8;
        at += UIBUILD_RECORD_HEAD;
        if (length > x->length - at || (kind == 'N' && flags & ~UIBUILD_FLAG_AFTER) ||
            (kind == 'L' && flags & ~UIBUILD_FLAG_SCOPED)) {
            *why = "ui_build_batch";
            return 0;
        }
        if (kind == 'L') {
            if (!id || id > UIBUILD_LUA_MAX || !(uirep_families & uibuild_lua_family[id])) {
                *why = "ui_build_lua";
                return 0;
            }
        } else if (kind == 'N') {
            if (id >= UIBUILD_CLAIMS || !(uirep_families & uibuild_claims[id].family)) {
                *why = "ui_build_claim";
                return 0;
            }
            uibuild_reader r = {x->buf + at, length, 0, NULL, x, 0};
            uint64_t a[UIBUILD_ARGS] = {0};
            uint32_t bits = 0;
            int gone = 0;
            if (uibuild_decode(&uibuild_claims[id], &r, record, a, &bits, &gone) < 0 || r.at != length) {
                *why = "ui_build_record";
                return 0;
            }
        } else {
            *why = "ui_build_batch";
            return 0;
        }
        at += length;
    }
    if (at != x->length) {
        *why = "ui_build_batch";
        return 0;
    }
    x->strings = 0;
    x->pool_length = 0;
    return 1;
}
/* One part, in the probe's frame on every client, in the slot's order: 1 = the batch is whole and checked,
 * 0 = more to come, -1 = dropped (a torn batch: the same parts on every client, so dropped everywhere),
 * -2 = stop (malformed). */
static int uibuild_part(unsigned slot, const unsigned char *data, unsigned n, const char **why) {
    if (slot < 1 || slot > PILOT_SLOTS || !uibuild_armed ||
        !uibuild_event_ok(slot, UIBUILD_OP_PART, data, n, why)) {
        if (!*why) {
            *why = "ui_build";
        }
        return -2;
    }
    uibuild_rx *x = &uibuild_rx_slot[slot - 1];
    unsigned seq = data[0], index = data[1], count = data[2], length = n - UIBUILD_PART_HEAD;
    InterlockedIncrement64(&uibuild_parts_in);
    if (x->state == UIBUILD_RX_READY || x->state == UIBUILD_RX_LUA) {
        *why = "ui_build_overlap";
        return -2;
    } /* the Lua core runs a batch at once */
    if (index == 0) {
        if (x->state == UIBUILD_RX_PARTS) {
            InterlockedIncrement64(&uibuild_torn);
        }
        x->state = UIBUILD_RX_PARTS;
        x->seq = (unsigned char)seq;
        x->count = (unsigned char)count;
        x->next = 0;
        x->length = 0;
    } else if (x->state != UIBUILD_RX_PARTS || seq != x->seq || index != x->next || count != x->count) {
        if (x->state == UIBUILD_RX_PARTS) {
            InterlockedIncrement64(&uibuild_torn);
        }
        x->state = UIBUILD_RX_IDLE;
        *why = "torn";
        return -1;
    }
    if (length > sizeof(x->buf) - x->length) {
        *why = "ui_build_batch";
        return -2;
    }
    memcpy(x->buf + x->length, data + UIBUILD_PART_HEAD, length);
    x->length += length;
    ++x->next;
    if (x->next < x->count) {
        return 0;
    }
    if (!uibuild_batch_ok(x, why)) {
        x->state = UIBUILD_RX_IDLE;
        return -2;
    }
    x->state = UIBUILD_RX_READY;
    x->at = UIBUILD_HEAD;
    x->record = 0;
    x->records = x->buf[1];
    x->strings = 0;
    x->pool_length = 0;
    memset(x->results, 0, sizeof(x->results));
    memset(x->ran, 0, sizeof(x->ran));
    x->hash = pstk_fnv(x->buf, x->length, 0x5549425549444231ULL ^ slot); /* "UIBUILD1" */
    InterlockedIncrement64(&uibuild_batches_in);
    return 1;
}
/* Where a claimed function is in X4. */
static void *uibuild_entry_of(unsigned claim) {
    if (uibuild_fn.entry) {
        return uibuild_fn.entry(claim);
    }
    return X4B(pnat_base, uiguard_tab[uibuild_guard_of[claim]].rva);
}
/* A record's answer into the batch's hash. */
static void uibuild_fold(uibuild_rx *x, uint64_t result, unsigned ran) {
    unsigned char b[9];
    for (unsigned i = 0; i < 8; i++) {
        b[i] = (unsigned char)(result >> (8 * i));
    }
    b[8] = (unsigned char)ran;
    x->hash = pstk_fnv(b, 9, x->hash);
}
/* A batch through: its hash into the frame's receipt. */
static void uibuild_done(uint64_t tick, uibuild_rx *x) {
    if (uibuild_frame_tick != tick) {
        uibuild_frame_tick = tick;
        uibuild_frame_batches = 0;
        uibuild_frame_hash = 0;
    }
    ++uibuild_frame_batches;
    uibuild_frame_hash =
            pstk_fnv((const unsigned char *)&x->hash, 8, uibuild_frame_hash ^ 0x5549425549444231ULL);
    x->state = UIBUILD_RX_IDLE;
}
/* The next record of slot `slot`'s ready batch. 1: a claimed call ran or was skipped (what). 2: a Lua record
 * for the Lua core (*lua, *payload, *length, *scope: run it in the slot's faction scope, then
 * uibuild_lua_done). 0: the batch is done. -1: stop (why). */
static int uibuild_step(unsigned slot, uint64_t tick, char *what, size_t capacity, unsigned *lua,
                        const unsigned char **payload, unsigned *length, const char **why, int *scope) {
    uibuild_rx *x = slot >= 1 && slot <= PILOT_SLOTS ? &uibuild_rx_slot[slot - 1] : NULL;
    if (scope) {
        *scope = 0;
    }
    if (!x || x->state != UIBUILD_RX_READY) {
        *why = "ui_build_step";
        return -1;
    }
    if (x->record >= x->records) {
        status_row row = status_begin(what, capacity);
        status_word(&row, "batch");
        status_uint(&row, "seq", x->seq);
        status_uint(&row, "records", x->records);
        uibuild_done(tick, x);
        return 0;
    }
    unsigned char *h = x->buf + x->at;
    unsigned kind = h[0], id = h[1], flags = h[2], n = h[3] | h[4] << 8, record = x->record;
    const unsigned char *data = h + UIBUILD_RECORD_HEAD;
    x->at += UIBUILD_RECORD_HEAD + n;
    if (kind == 'L') {
        *lua = id;
        *payload = data;
        *length = n;
        x->state = UIBUILD_RX_LUA;
        if (uibuild_factions && slot >= 2) {
            if ((flags & UIBUILD_FLAG_SCOPED) && id <= 2 && uitrade_wanted()) {
                if (scope) {
                    *scope = 1;
                }
                return 2;
            } /* the slot's faction pays */
            /* refused at capture; a client that sent one anyway: skipped everywhere */
            x->state = UIBUILD_RX_READY;
            x->ran[record] = 2;
            uibuild_fold(x, 0, 2);
            ++x->record;
            InterlockedIncrement64(&uibuild_records_skipped);
            status_row row = status_begin(what, capacity);
            status_separate(&row);
            status_append_text(&row, "lua");
            status_append_uint(&row, id);
            status_text(&row, "skipped", "factions");
            return 1;
        }
        return 2;
    }
    const uibuild_claim *c = &uibuild_claims[id];
    uint64_t a[UIBUILD_ARGS] = {0};
    uint32_t bits = 0;
    int gone = 0;
    uibuild_arena_used = 0;
    uibuild_reader r = {data, n, 0, NULL, x, 1};
    int decoded = uibuild_decode(c, &r, record, a, &bits, &gone);
    if (decoded < 0) {
        *why = r.why ? "ui_build_record" : "ui_ref_mismatch";
        return -1;
    }
    const char *skip = NULL;
    int plan = !strcmp(c->name, UIBUILD_PLAN_CLAIM), scoped = uibuild_factions && slot >= 2;
    if (uibuild_slot_refusal(c, slot, c->slots == UIBUILD_SLOTS_INVENTORY_ARG ? a[c->arg] : 0, &skip)) {
    } else if (gone == 1) {
        skip = "gone";
    } else if (gone == 2) {
        skip = "depends";
    } else if (uibuild_other_ship(c, a, slot)) {
        skip = "other_slot_ship";
    } else if ((flags & UIBUILD_FLAG_AFTER) &&
               (!record || x->ran[record - 1] != 1 || !x->results[record - 1])) {
        skip = "condition";
    } else if (
            !strcmp(c->name,
                    "ReserveBuildPlot")) { /* the plot's faction: "player", in factions mode slot k's own */
        const char *want = scoped ? uibuild_faction_id[slot - 1] : "player",
                   *given = (const char *)(uintptr_t)a[1];
        if (!want[0] || !given || strcmp(given, want)) {
            skip = "faction";
        }
    }
    /* Factions mode, slots 2+: the call runs with X4's player faction = the slot's (the trade family's
     * scope). */
    if (!skip && scoped) {
        int s = uitrade_scope_enter(slot);
        if (s < 0) {
            skip = "scope";
        } else if (!s) {
            scoped = 0;
        }
    }
    ++x->record;
    if (skip) {
        x->ran[record] = 2;
        uibuild_fold(x, 0, 2);
        InterlockedIncrement64(&uibuild_records_skipped);
        if (plan) {
            InterlockedIncrement64(&uicons_skipped);
        }
        status_row row = status_begin(what, capacity);
        status_separate(&row);
        status_append_text(&row, c->name);
        status_text(&row, "skipped", skip);
        return 1;
    }
    /* The plot's size and centre as they are now: the menu read them before its ExtendBuildPlot ran. */
    if (!strcmp(c->name, "PayBuildPlotSize") && (flags & UIBUILD_FLAG_AFTER) && uibuild_fn.plot_size &&
        uibuild_fn.plot_center) {
        uibuild_fn.plot_size((void *)(uintptr_t)a[1], a[0]);
        uibuild_fn.plot_center((void *)(uintptr_t)a[2], a[0]);
    }
    void *entry = plan ? NULL : uibuild_entry_of(id);
    uint64_t result = 0;
    int fault = 0, plan_ran = 0;
    const char *plan_skip = NULL;
    /* An inventory mod of slots 2+: X4's "the player" is the slot's own for the call. A scope that cannot be
     * entered stops the replay: the record never runs on slot 1's inventory on some clients. */
    const int own =
            slot >= 2 && uibuild_inventory_claim(c, c->slots == UIBUILD_SLOTS_INVENTORY_ARG ? a[c->arg] : 0);
    if (own) {
        if (!(uibuild_own_enter ? uibuild_own_enter : mpp_call_enter)(slot)) {
            if (scoped) {
                uitrade_scope_leave();
            }
            *why = "ui_build_inventory_scope";
            return -1;
        }
        InterlockedIncrement64(&uibuild_own_scopes);
    }
    __try {
        if (plan) {
            result = uicons_apply(slot, a[0], &plan_skip,
                                  &plan_ran); /* X4's commit path with the carried plan */
        } else if (strchr(c->spec, 'f')) {
            float v;
            memcpy(&v, &bits, 4);
            ((uibuild_float1_fn)entry)(a[0], v);
        } else {
            result = ((uibuild_call_fn)entry)(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9],
                                              a[10], a[11]);
        }
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (own && !(uibuild_own_leave ? uibuild_own_leave : mpp_call_leave)(slot) && !fault) {
        *why = "ui_build_inventory_scope";
        return -1;
    }
    if (scoped && !uitrade_scope_leave() && !fault) {
        *why = "ui_trade_scope";
        return -1;
    }
    if (fault) {
        *why = "ui_fault";
        return -1;
    }
    if (plan && !plan_ran) {
        x->ran[record] = 2;
        uibuild_fold(x, 0, 2);
        InterlockedIncrement64(&uibuild_records_skipped);
        InterlockedIncrement64(&uicons_skipped);
        status_row row = status_begin(what, capacity);
        status_separate(&row);
        status_append_text(&row, c->name);
        status_text(&row, "skipped", plan_skip ? plan_skip : "plan");
        return 1;
    }
    if (plan) {
        x->results[record] = result;
        x->ran[record] = 1;
        uibuild_fold(x, result, 1);
        InterlockedIncrement64(&uibuild_records_ran);
        /* the station and the base the plan was made against: the open station menu reloads the plan once the
         * planned sequence is no longer that base (native_gate_ui_build_core.lua K.plan_settle; X4's build
         * storage script takes the new build task over at its next turn, not at this commit) */
        status_row row = status_begin(what, capacity);
        status_separate(&row);
        status_append_text(&row, c->name);
        status_uint(&row, "task", result ? 1u : 0u);
        status_hex64(&row, "plan", result);
        status_hex64(&row, "base", uicons_rx_base());
        status_u64(&row, "station", a[0]);
        return 1;
    }
    const char *reason = NULL;
    uint64_t value = 1;
    switch (c->ret) {
        case UIBUILD_RET_BOOL:
            value = result & 0xffu;
            break;
        case UIBUILD_RET_U64:
            value = result;
            break;
        case UIBUILD_RET_REASON:
            reason = (const char *)(uintptr_t)result;
            value = reason && !reason[0];
            break;
        case UIBUILD_RET_STRUCT_REASON:
            memcpy(&reason, (const void *)(uintptr_t)a[0], 8);
            value = reason && !reason[0];
            break;
        default:
            value = 1;
            break;
    }
    x->results[record] = value;
    x->ran[record] = 1;
    uibuild_fold(x, value, 1);
    InterlockedIncrement64(&uibuild_records_ran);
    char text[48] = "";
    if (reason) {
        size_t k = 0;
        for (; reason[k] && k < sizeof(text) - 1; k++) {
            text[k] = (char)(reason[k] == ' ' || reason[k] == ',' ? '_' : reason[k]);
        }
        text[k] = 0;
    }
    if (c->ret == UIBUILD_RET_REASON || c->ret == UIBUILD_RET_STRUCT_REASON) {
        status_row row = status_begin(what, capacity);
        status_key(&row, c->name);
        status_append_text(&row, text[0] ? text : "ok");
    } else if (c->ret == UIBUILD_RET_VOID) {
        status_row row = status_begin(what, capacity);
        status_separate(&row);
        status_append_text(&row, c->name);
    } else {
        status_row row = status_begin(what, capacity);
        status_key(&row, c->name);
        status_append_u64(&row, value);
    }
    return 1;
}
/* The Lua core ran a Lua record: its answer joins the batch's hash. */
static int uibuild_lua_done(unsigned slot, int ok) {
    uibuild_rx *x = slot >= 1 && slot <= PILOT_SLOTS ? &uibuild_rx_slot[slot - 1] : NULL;
    if (!x || x->state != UIBUILD_RX_LUA) {
        return 0;
    }
    unsigned record = x->record++;
    x->ran[record] = ok ? 1 : 3;
    x->results[record] = ok != 0;
    uibuild_fold(x, ok != 0, ok ? 1 : 3);
    InterlockedIncrement64(&uibuild_lua_records);
    x->state = UIBUILD_RX_READY;
    return 1;
}
