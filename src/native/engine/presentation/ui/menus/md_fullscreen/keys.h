/* MD full screen, part: the scene's keys, through the stock record.
 * A key runs X4's handler on every client at the record's tick. A stop never takes another slot's
 * scene, and another slot's key raises no UI event on this client. */

/* ---- The scene's keys, through the stock record (players/input/pilot_stock.h) ---- */

/* One of the handler's ids while the module runs: the same answer on every client, the record's verdict. */
static int mfs_key_replayed(unsigned kind, int id) {
    if (!mfs_armed || kind != PSTK_ACTION) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof(mfs_key_ids) / sizeof(*mfs_key_ids); i++) {
        if (mfs_key_ids[i] == id) {
            return 1;
        }
    }
    return 0;
}
/* This client's dispatch of the id (map: the actions' multimap): the other handlers run here, as a
 * presentation id's. X4's handler is the record's when this client registered it, that is when it presents
 * the scene. 1: handled. */
static int mfs_key_local(unsigned char *map, int id, int scripted) {
    pnat_node *upper = NULL, *n = map ? pnat_first((pnat_node *)map, id, &upper) : NULL;
    int ours = 0;
    if (!scripted && !pstk_focused()) {
        InterlockedIncrement64(&mfs_key_unfocused);
        return 1;
    } /* the focus rule: an action engages */
    pstk_local_note(PSTK_ACTION, id, scripted);
    if (pres_slot && pilot_slots[pres_slot - 1].dead && !pres_has_seat()) {
        InterlockedIncrement64(&mfs_key_dropped);
        return 1;
    }
    const int presented = pres_local_enter();
    InterlockedIncrement(&uirep_dispatch_depth);
    while (n && n != upper) {
        pnat_node *next = pnat_next(n);
        if (n->handler == (void *)mfs_fn.key) {
            ours = 1;
        } else {
            pstk_call(n->handler, PSTK_ACTION, id, 0);
        }
        n = next;
    }
    InterlockedDecrement(&uirep_dispatch_depth);
    pres_local_leave(presented);
    if (!ours) {
        InterlockedIncrement64(&mfs_key_unpresented);
        return 1;
    } /* no scene of this client's takes it */
    if (!pstk_capturing) {
        InterlockedIncrement64(&mfs_key_dropped);
        return 1;
    }
    if (pstk_record_event(PSTK_ACTION, (unsigned)id, 0)) {
        InterlockedIncrement64(&mfs_key_recorded);
    }
    return 1;
}
/* The record's id, applied on every client in its slot's replay; pstk_scope_slot is 0 in the canonical one,
 * slot 1's. */
static void mfs_key_apply(int id) {
    const unsigned slot = pstk_scope_slot ? pstk_scope_slot : 1u;
    unsigned char *masked[MFS_MAX], *const manager = mfs_manager();
    unsigned n = 0;
    if (!mfs_fn.key) {
        return;
    }
    /* A stop takes the first abortable scene: not another slot's. */
    if (id == MFS_KEY_STOP || id == MFS_KEY_MAP) {
        for (unsigned i = 0; i < MFS_MAX; i++) {
            unsigned char *const c = mfs[i].cutscene;
            unsigned char abortable = 0;
            if (!mfs[i].used || !mfs[i].owner || mfs[i].owner == slot ||
                !mfs_listed(manager, MFS_LIST, c, mfs[i].id) ||
                !read_local(c + MFS_ABORTABLE, &abortable, 1) || !abortable) {
                continue;
            }
            c[MFS_ABORTABLE] = 0;
            masked[n++] = c;
        }
    }
    const int foreign = slot != stats.slot;
    mfs_key_foreign_now = foreign;
    mfs_fn.key(id);
    mfs_key_foreign_now = 0;
    for (unsigned i = 0; i < n; i++) {
        masked[i][MFS_ABORTABLE] = 1;
    }
    InterlockedIncrement64(&mfs_key_applied);
    if (foreign) {
        InterlockedIncrement64(&mfs_key_foreign);
    }
    if (n) {
        InterlockedExchangeAdd64(&mfs_key_masked, (LONG64)n);
    }
}
/* deactivate_cinematic_camera's call of the UI's event, through its stub: not raised here for another slot's
 * key. */
__attribute__((noinline)) static void mfs_raise(void *sink, void *name) {
    if (mfs_key_foreign_now && GetCurrentThreadId() == ui_thread) {
        InterlockedIncrement64(&mfs_key_raises);
        return;
    }
    mfs_fn.raise(sink, name);
}
