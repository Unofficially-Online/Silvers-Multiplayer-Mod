/* UI construct, part: the commit, own code following SetConstructionSequenceFromConstructionMap;
 * the claim's apply and a scripted plan's commit. */

/* ---- The commit: own code following SetConstructionSequenceFromConstructionMap ---- */

/* XLib references taken and dropped as X4's commit takes and drops them. */
static void uicons_acquire(unsigned char *o) {
    InterlockedCompareExchange((volatile LONG *)(o + UICONS_REFS + 4), 2, 1);
    InterlockedExchangeAdd((volatile LONG *)(o + UICONS_REFS), 1);
}
static void uicons_release(unsigned char *o) {
    if (!o) {
        return;
    }
    unsigned char *c = o + UICONS_REFS - 8;
    if (InterlockedExchangeAdd((volatile LONG *)(c + 8), -1) == 1 &&
        InterlockedCompareExchange((volatile LONG *)(c + 0xc), 3, 2) == 2) {
        ((void (*)(void *))(**(void ***)c))(c);
    }
}
/* Resolve the names, check base, plot and owner: 1 ready, 0 skipped (*skip, the same on every client). */
static int uicons_prepare(unsigned char *object, uint64_t container, uicons_plan *p, const char **skip) {
    if (!uicons_is(object, UICONS_IS_CLASS_SLOT, UICONS_CLASS_CONTAINER)) {
        *skip = "container";
        return 0;
    }
    if (uicons_fingerprint(uicons_planned(object)) != p->base) {
        *skip = "plan_changed";
        return 0;
    }
    uint32_t plot[6];
    uicons_plot(container, plot);
    if (memcmp(plot, p->plot, 24)) {
        *skip = "plot_changed";
        return 0;
    }
    for (unsigned i = 0; i < p->count; i++) {
        uicons_entry *e = &p->e[i];
        char name[UIBUILD_STRING_MAX + 1];
        unsigned n = 0;
        e->macro_ptr = uicons_macro(e->macro, (unsigned)strlen(e->macro));
        if (!e->macro_ptr || !uicons_macro_name(e->macro_ptr, name, &n) || strcmp(name, e->macro)) {
            *skip = "macro";
            return 0;
        }
        e->conn_ptr = e->conn ? uicons_connection(e->macro_ptr, e->conn, (unsigned)strlen(e->conn)) : NULL;
        if (e->conn && !e->conn_ptr) {
            *skip = "connection";
            return 0;
        }
        e->pred_conn_ptr = e->pred_conn ? uicons_connection(p->e[e->pred].macro_ptr, e->pred_conn,
                                                            (unsigned)strlen(e->pred_conn))
                                        : NULL;
        if (e->pred_conn && !e->pred_conn_ptr) {
            *skip = "connection";
            return 0;
        }
    }
    return 1;
}
/* The stock function's walk with the built sequence; *valid = X4 kept the task. 1 ran, 0 skipped (*skip). */
static int uicons_build(unsigned char *object, void *faction, int *valid, const char **skip) {
    *valid = 0;
    void *context = NULL;
    if (!uicons_fn.build_context || !uicons_fn.build_context(object, &context) || !context) {
        *skip = "build_context";
        return 0;
    }
    unsigned char *parent = uicons_ptr((unsigned char *)context + UICONS_PARENT);
    while (parent && !uicons_is(parent, UICONS_IS_DERIVED_SLOT, UICONS_CLASS_BUILD_PARENT)) {
        parent = uicons_ptr(parent + UICONS_PARENT);
    }
    if (!parent) {
        *skip = "build_parent";
        return 0;
    }
    unsigned char *task = uicons_fn.allocate(UICONS_BUILD_TASK_SIZE, 0, 0, 0, 0x10);
    if (!task) {
        *skip = "allocate";
        return 0;
    }
    uicons_acquire(parent);
    uicons_acquire(object);
    void *holder_object = object, *holder_parent = parent;
    task = uicons_fn.build_task(task, &holder_object, &holder_parent, faction, uicons_sequence, 0, 0);
    uicons_release(holder_object);
    uicons_release(holder_parent);
    uint32_t a = 0;
    uint64_t b = 0, c = 0;
    unsigned char d = 0;
    read_local(task + 0x10, &a, 4);
    read_local(task + 0x18, &b, 8);
    read_local(task + 0x20, &c, 8);
    read_local(task + 0x28, &d, 1);
    *valid = a && b && (!d || c);
    if (!*valid) {
        ((void (*)(void *, unsigned))(*(void ***)task)[0])(task, 1);
    }
    return 1;
}
/* One plan at its apply: 1 ran, *value the planned sequence's fingerprint after it or 0 when X4 kept no task;
 * 0 skipped. */
static int uicons_commit(uint64_t container, uicons_plan *p, void *faction, uint64_t *value,
                         const char **skip) {
    unsigned char *object = uirep_component(container);
    *value = 0;
    if (!object) {
        *skip = "gone";
        return 0;
    }
    if (!uicons_ready) {
        *skip = "plan_off";
        return 0;
    }
    if (!uicons_prepare(object, container, p, skip)) {
        return 0;
    }
    if (!faction || uitrade_owner(object) != faction) {
        *skip = "owner";
        return 0;
    }
    /* The source sequence: every entry X4's copy reads, each with an upgrade plan X4 made. */
    unsigned bookmarks = 0;
    for (unsigned i = 0; i < p->count; i++) {
        unsigned char *e = uicons_source[i];
        const uicons_entry *s = &p->e[i];
        memset(e, 0, UICONS_ENTRY_SIZE);
        uicons_fn.upgrade_init(e + UICONS_E_UPGRADE);
        memcpy(e + UICONS_E_ID, &s->id, 8);
        memcpy(e + UICONS_E_MACRO, &s->macro_ptr, 8);
        memcpy(e + UICONS_E_CONNECTION, &s->conn_ptr, 8);
        void *pred = s->pred != UICONS_NONE ? (void *)uicons_source[s->pred] : NULL;
        memcpy(e + UICONS_E_PRED, &pred, 8);
        memcpy(e + UICONS_E_PRED_CONNECTION, &s->pred_conn_ptr, 8);
        memcpy(e + UICONS_E_TRANSFORM, s->transform, 64);
        e[UICONS_E_FIXED] = (s->flags & UICONS_F_FIXED) != 0;
        e[UICONS_E_FLAG] = (s->flags & UICONS_F_FLAG) != 0;
        e[UICONS_E_BOOKMARK] = (s->flags & UICONS_F_BOOKMARK) != 0;
        if (s->loadout) {
            uicons_fn.upgrade_from(e + UICONS_E_UPGRADE, s->macro_ptr, s->loadout);
        }
        uicons_source_ptrs[i] = e;
        if (e[UICONS_E_BOOKMARK]) {
            uicons_source_bookmarks[bookmarks++] = i;
        }
    }
    void *v[6] = {uicons_source_ptrs,
                  uicons_source_ptrs + p->count,
                  uicons_source_ptrs + p->count,
                  uicons_source_bookmarks,
                  uicons_source_bookmarks + bookmarks,
                  uicons_source_bookmarks + bookmarks};
    memset(uicons_sequence, 0, sizeof(uicons_sequence));
    memcpy(uicons_sequence, v, sizeof(v));
    memcpy(uicons_sequence + 0x30, &p->bookmark, 4);
    uicons_sequence[0x34] = p->seq_flag;
    int valid = 0, ran = uicons_build(object, faction, &valid, skip);
    for (unsigned i = 0; i < p->count; i++) {
        uicons_fn.upgrade_free(uicons_source[i] + UICONS_E_UPGRADE);
    }
    if (!ran) {
        return 0;
    }
    InterlockedIncrement64(&uicons_ran);
    if (valid) {
        InterlockedIncrement64(&uicons_valid);
    }
    *value = valid ? uicons_fingerprint(uicons_planned(object)) | 1u : 0;
    return 1;
}
/* The claim's apply (uibuild_step, inside the slot's faction scope in factions mode): the faction X4's commit
 * names is X4's player faction as it is now, as the stock function reads it. */
static uint64_t uicons_apply(unsigned slot, uint64_t container, const char **skip, int *ran) {
    (void)slot;
    uint64_t value = 0;
    *ran = uicons_commit(container, &uicons_rx_plan, *uitrade_player_faction(), &value, skip);
    return value;
}
/* gate.ui_build_plan: a scripted plan commit of this client's slot in a local phase, the record a person's
 * confirm makes. 1 in the open batch, or 0 and why: a row, nothing anywhere. */
static int uicons_script_plan(uint64_t container, const char *spec, const char **why) {
    const uibuild_claim *c = NULL;
    unsigned index = 0;
    for (unsigned i = 0; i < UIBUILD_CLAIMS; i++) {
        if (!strcmp(uibuild_claims[i].name, UIBUILD_PLAN_CLAIM)) {
            c = &uibuild_claims[i];
            index = i;
        }
    }
    if (!c || !uibuild_armed || !(uirep_families & UIREP_FAMILY_BUILD) || !uicons_ready) {
        *why = "plan_off";
        return 0;
    }
    if (!uirep_capture_now() || InterlockedCompareExchange(&rid_probe_frame, 0, 0)) {
        *why = "not_local";
        return 0;
    }
    unsigned slot = pstk_capture_slot;
    if (uibuild_slot_refusal(c, slot, 0, why)) {
        uibuild_note(c->name, *why);
        return 0;
    }
    unsigned char *object = uirep_component(container);
    void *own = uibuild_factions && slot >= 2 ? uitrade_slot_faction(slot) : *uitrade_player_faction();
    if (!object || !own || uitrade_owner(object) != own) {
        *why = object ? "owner" : "unmapped";
        uibuild_note(c->name, *why);
        return 0;
    }
    for (int attempt = 0; attempt < 2; attempt++) {
        uibuild_writer w;
        uibuild_writer_start(&w);
        uibuild_component(&w, container, 0);
        uicons_spec_out(&w, container, spec);
        if (w.why) {
            *why = w.why;
            uibuild_note(c->name, w.why);
            return 0;
        }
        int appended = uibuild_append('N', index, 0, w.b, w.n, &w);
        if (appended > 0) {
            InterlockedIncrement64(&uibuild_captured);
            InterlockedIncrement64(&uicons_captured);
            return 1;
        }
        if (appended == 0 || attempt || !uibuild_open_records) {
            break;
        }
        uibuild_flush("full");
    }
    *why = "too_long";
    uibuild_note(c->name, *why);
    return 0;
}
