/* UI build, part: the claimed call's decision in a local phase and the menu's predicted answer;
 * a Lua record; the open batch out as parts; a received part's check. */

/* ---- A claimed call or a Lua record into the open batch ---- */

/* A fresh writer on the record buffer and its string pool. */
static void uibuild_writer_start(uibuild_writer *w) {
    w->b = uibuild_record_buffer;
    w->n = 0;
    w->capacity = UIBUILD_BATCH_MAX - UIBUILD_HEAD - UIBUILD_RECORD_HEAD;
    w->why = NULL;
    w->strings = uibuild_open_strings;
    memcpy(w->string_at, uibuild_open_string_at, sizeof(unsigned) * uibuild_open_strings);
    w->pool = uibuild_record_pool;
    memcpy(w->pool, uibuild_open_pool, uibuild_open_pool_length);
    w->pool_length = uibuild_open_pool_length;
}
/* The claimed call, in a local phase (the guard's rule): 1 = handled, *ret the menu's answer; 0 = the guard
 * decides. */
static int uibuild_claim_decide(unsigned index, const uint64_t *frame, uint64_t *ret) {
    const uibuild_claim *c = index < UIGUARD_MAX ? uibuild_claim_at[index] : NULL;
    if (!c || !uibuild_armed || !(uirep_families & c->family)) {
        return 0;
    }
    const uiguard_entry *e = &uiguard_tab[index];
    const char *why = NULL;
    uint64_t neutral = 0;
    if (c->ret == UIBUILD_RET_REASON) {
        neutral = (uint64_t)(uintptr_t)"x4lan_refused";
    } else if (c->ret == UIBUILD_RET_STRUCT_REASON) {
        unsigned char *out = (unsigned char *)(uintptr_t)uiguard_arg(frame, 0);
        if (out) {
            static const char refused[] = "x4lan_refused";
            const char *text = refused;
            memset(out, 0, e->size ? e->size : 24);
            memcpy(out, &text, 8);
        }
        neutral = (uint64_t)(uintptr_t)out;
    }
    unsigned slot = pstk_capture_slot;
    if (uibuild_slot_refusal(
                c, slot, c->slots == UIBUILD_SLOTS_INVENTORY_ARG ? uiguard_arg(frame, c->arg) : 0, &why)) {
        uibuild_note(c->name, why);
        *ret = neutral;
        return 1;
    }
    {
        uint64_t args[UIBUILD_ARGS];
        for (unsigned i = 0; i < UIBUILD_ARGS; i++) {
            args[i] = uiguard_arg(frame, i);
        }
        if (uibuild_other_ship(c, args, slot)) {
            uibuild_note(c->name, "other_slot_ship");
            *ret = neutral;
            return 1;
        }
    }
    /* A plan only for a station of the slot's own faction (coop: the player faction; checked again at the
     * apply). */
    int plan = !strcmp(c->name, UIBUILD_PLAN_CLAIM);
    if (plan) {
        unsigned char *object = uirep_component(uiguard_arg(frame, 0));
        void *own = uibuild_factions && slot >= 2 ? uitrade_slot_faction(slot) : *uitrade_player_faction();
        if (!object || !own || uitrade_owner(object) != own) {
            uibuild_note(c->name, object ? "owner" : "unmapped");
            *ret = neutral;
            return 1;
        }
    }
    /* What the menu reads at once, decided before anything is queued: the query's answer for a call with a
     * check-only flag. */
    uint64_t answer = neutral;
    if (c->pred == UIBUILD_PRED_CHECK) {
        uint64_t a[UIBUILD_ARGS];
        for (unsigned i = 0; i < UIBUILD_ARGS; i++) {
            a[i] = uiguard_arg(frame, i);
        }
        int k = e->checkonly;
        if (k < 0 || (unsigned)k >= UIBUILD_ARGS) {
            uibuild_note(c->name, "checkonly");
            *ret = neutral;
            return 1;
        }
        a[k] = 1;
        uibuild_tramp_fn f = (uibuild_tramp_fn)uiguard_tramp[index];
        answer = f(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11]);
        InterlockedIncrement64(&uibuild_checks);
    }
    uibuild_writer w;
    unsigned flags = 0;
    for (int attempt = 0; attempt < 2; attempt++) {
        uibuild_writer_start(&w);
        if (!uibuild_encode(c, frame, &w)) {
            uibuild_note(c->name, w.why);
            *ret = neutral;
            return 1;
        }
        flags = 0;
        if (c->after && uibuild_open_records) {
            unsigned k = uibuild_open_claim[uibuild_open_records - 1];
            if (k && !strcmp(uibuild_claims[k - 1].name, c->after)) {
                flags |= UIBUILD_FLAG_AFTER;
            }
        }
        int appended = uibuild_append('N', (unsigned)(c - uibuild_claims), flags, w.b, w.n, &w);
        if (appended > 0) {
            break;
        }
        if (appended == 0 || attempt || !uibuild_open_records) {
            uibuild_note(c->name, "too_long");
            *ret = neutral;
            return 1;
        }
        /* the open batch is full: it goes out first, this call starts the next one (a reference into it is
         * lost: refuse) */
        uibuild_flush("full");
        if (strpbrk(c->spec, "tB") || flags) {
            uibuild_note(c->name, "split");
            *ret = neutral;
            return 1;
        }
    }
    InterlockedIncrement64(&uibuild_captured);
    if (plan) {
        InterlockedIncrement64(&uicons_captured);
    }
    unsigned record = uibuild_open_records - 1;
    switch (c->pred) {
        case UIBUILD_PRED_TRUE:
            *ret = 1;
            break;
        case UIBUILD_PRED_CHECK:
            *ret = answer;
            break;
        case UIBUILD_PRED_TOKEN:
            uibuild_tokens[record] = UIBUILD_TOKEN | ((uint64_t)uibuild_seq << 8) | record;
            *ret = uibuild_tokens[record];
            break;
        default:
            *ret = 0;
            break;
    }
    return 1;
}
/* A Lua record from the Lua core, its codec's bytes: 1 = in the open batch. scoped: made inside a
 * construction scope (the budget's money, a plot, a builder's fee); in factions mode slots 2+ may make those,
 * their faction pays. */
static int uibuild_add_lua(unsigned id, const unsigned char *payload, unsigned length, int scoped,
                           const char **why) {
    if (!uibuild_armed || !id || id > UIBUILD_LUA_MAX || !(uirep_families & uibuild_lua_family[id])) {
        *why = "family";
        return 0;
    }
    if (uibuild_factions && pstk_capture_slot >= 2 && !(scoped && id <= 2 && uitrade_wanted())) {
        *why = "factions";
        return 0;
    }
    for (int attempt = 0; attempt < 2; attempt++) {
        int appended = uibuild_append('L', id, scoped ? UIBUILD_FLAG_SCOPED : 0, payload, length, NULL);
        if (appended > 0) {
            InterlockedIncrement64(&uibuild_captured);
            return 1;
        }
        if (appended == 0 || attempt || !uibuild_open_records) {
            break;
        }
        uibuild_flush("full");
    }
    *why = "too_long";
    return 0;
}

/* ---- Batches out ---- */

/* The open batch goes out as parts, all of them or none (nothing ran anywhere when it is dropped). */
static int uibuild_flush(const char *reason) {
    (void)reason;
    if (!uibuild_open_records || uibuild_flushing) {
        return 0;
    }
    unsigned total = UIBUILD_HEAD + uibuild_open_length,
             parts = (total + UIBUILD_PART_DATA - 1) / UIBUILD_PART_DATA;
    static unsigned char batch[UIBUILD_BATCH_MAX];
    batch[0] = UIBUILD_VERSION;
    batch[1] = (unsigned char)uibuild_open_records;
    memcpy(batch + UIBUILD_HEAD, uibuild_open, uibuild_open_length);
    const char *why = NULL;
    if (parts > UIBUILD_PARTS_MAX || total > UIBUILD_BATCH_MAX) {
        why = "too_long";
    } else if (UIREP_QUEUE - uirep_queue_count < parts) {
        why = "queue_full";
    }
    if (why) {
        uibuild_note("batch", why);
        InterlockedIncrement64(&uibuild_dropped);
        uibuild_reset_open();
        ++uibuild_seq;
        return 0;
    }
    uibuild_flushing = 1;
    unsigned pushed = 0;
    for (unsigned p = 0; p < parts; p++) {
        unsigned char part[UIREP_EVENT_MAX];
        unsigned at = p * UIBUILD_PART_DATA,
                 n = total - at < UIBUILD_PART_DATA ? total - at : UIBUILD_PART_DATA;
        part[0] = uibuild_seq;
        part[1] = (unsigned char)p;
        part[2] = (unsigned char)parts;
        memcpy(part + UIBUILD_PART_HEAD, batch + at, n);
        if (!uirep_push(UIBUILD_OP_PART, part, UIBUILD_PART_HEAD + n)) {
            break;
        }
        ++pushed;
    }
    uibuild_flushing = 0;
    if (pushed != parts) {
        uibuild_note("batch", pushed ? "torn" : "refused");
        InterlockedIncrement64(&uibuild_dropped);
    } else {
        InterlockedIncrement64(&uibuild_batches_out);
        InterlockedExchangeAdd64(&uibuild_parts_out, (LONG64)parts);
    }
    uibuild_reset_open();
    ++uibuild_seq;
    return pushed == parts;
}
/* uirep_push: an event of another family closes the open batch first (call order across families). */
static void uibuild_before_push(unsigned op) {
    if (op != UIBUILD_OP_PART && uibuild_open_records && !uibuild_flushing) {
        uibuild_flush("event");
    }
}

/* ---- The wire (every client) ---- */

/* A received part: its slot may send this family's parts. */
static int uibuild_event_ok(unsigned slot, unsigned op, const unsigned char *data, unsigned n,
                            const char **why) {
    (void)slot;
    if (op != UIBUILD_OP_PART || !(uirep_families & UIBUILD_FAMILIES) || n <= UIBUILD_PART_HEAD || !data[2] ||
        data[2] > UIBUILD_PARTS_MAX || data[1] >= data[2]) {
        *why = "ui_build";
        return 0;
    }
    return 1;
}
