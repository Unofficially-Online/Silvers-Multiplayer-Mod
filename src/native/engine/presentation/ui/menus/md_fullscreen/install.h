/* MD full screen, part: arming, the install in the probe's frame, the table's upkeep, the restore and
 * the MD_FULLSCREEN status row. */

/* ---- Arm, install, the frame, restore ---- */

/* 1 when every function this module patches or calls is the pinned one; checked once. */
static int mfs_pins(void) {
    if (!mfs_pins_checked) {
        int ok = hash_ok(X4P(MFS_ENTER), MFS_ENTER_SIZE, MFS_ENTER_SHA) &&
                 hash_ok(X4P(MFS_UPDATE), MFS_UPDATE_SIZE, MFS_UPDATE_SHA) &&
                 hash_ok(X4P(MFS_PASS), MFS_PASS_SIZE, MFS_PASS_SHA) &&
                 hash_ok(X4P(MFS_LISTENER), MFS_LISTENER_SIZE, MFS_LISTENER_SHA) &&
                 hash_ok(X4P(MFS_SELECT), MFS_SELECT_SIZE, MFS_SELECT_SHA) &&
                 hash_ok(X4P(MFS_INSERT), MFS_INSERT_SIZE, MFS_INSERT_SHA) &&
                 hash_ok(X4P(MFS_RECOMPUTE), MFS_RECOMPUTE_SIZE, MFS_RECOMPUTE_SHA) &&
                 hash_ok(X4P(MFS_CUTSCENE_UPDATE), MFS_CUTSCENE_UPDATE_SIZE, MFS_CUTSCENE_UPDATE_SHA) &&
                 hash_ok(X4P(MFS_SHOT_UPDATE), MFS_SHOT_UPDATE_SIZE, MFS_SHOT_UPDATE_SHA) &&
                 hash_ok(X4P(MFS_ANIMATED_UPDATE), MFS_ANIMATED_UPDATE_SIZE, MFS_ANIMATED_UPDATE_SHA) &&
                 hash_ok(X4P(MFS_KEY), MFS_KEY_SIZE, MFS_KEY_SHA) &&
                 hash_ok(X4P(MFS_STOP_FIRST), MFS_STOP_FIRST_SIZE, MFS_STOP_FIRST_SHA) &&
                 hash_ok(X4P(MFS_STOP_CINEMATIC), MFS_STOP_CINEMATIC_SIZE, MFS_STOP_CINEMATIC_SHA) &&
                 hash_ok(X4P(MFS_DEACTIVATE), MFS_DEACTIVATE_SIZE, MFS_DEACTIVATE_SHA);
        mfs_pins_checked = ok ? 1 : -1;
    }
    return mfs_pins_checked == 1;
}
static int (*mfs_pin)(void) = mfs_pins; /* tests replace it */
/* gate.md_fullscreen(1): before the first tick, after gate.md_media(1). The sites change in the probe's frame
 * once the slots' near page is there (mfs_frame); until then X4's own way. */
static int mfs_arm(void) {
    if (mfs_armed) {
        return stats.active != 0; /* an identical re-arm after a loading-UI reload */
    }
    if (!image || !stats.active) {
        mfs_why = "not_started";
        return 0;
    }
    if (stats.issued || GetCurrentThreadId() != ui_thread) {
        mfs_why = "late_or_thread";
        return 0;
    }
    if (!mdv_armed) {
        mfs_why = "md_media";
        return 0;
    }
    if (!mfs_pin()) {
        mfs_why = "pins";
        return 0;
    }
    mfs_base = image;
    mfs_fn.enter = (mfs_enter_fn)(X4P(MFS_ENTER));
    mfs_fn.insert = (mfs_insert_fn)(X4P(MFS_INSERT));
    mfs_fn.recompute = (mfs_recompute_fn)(X4P(MFS_RECOMPUTE));
    mfs_fn.select = (mfs_select_fn)(X4P(MFS_SELECT));
    mfs_fn.key = (mfs_key_fn)(X4P(MFS_KEY));
    mfs_fn.raise = (mfs_raise_fn)(X4P(MFS_RAISE));
    mfs_key_recorded = mfs_key_applied = mfs_key_foreign = mfs_key_unpresented = mfs_key_unfocused =
            mfs_key_dropped = mfs_key_masked = mfs_key_raises = 0;
    mfs_key_foreign_now = 0;
    memset(mfs, 0, sizeof(mfs));
    memset(&mfs_mark, 0, sizeof(mfs_mark));
    mfs_install_tried = 0;
    mfs_end_held = 0;
    mfs_end_rng = NULL;
    mfs_seen = mfs_owned = mfs_hidden = mfs_shown = mfs_cameras = mfs_passes = mfs_skipped = mfs_held =
            mfs_listener_local = mfs_rng_moved = 0;
    mfs_gone = mfs_full = mfs_camera_full = 0;
    mfs_armed = 1;
    mfs_why = "-";
    return 1;
}
/* The end's stub: X4's end of the presentation or the jump past it (mfs_leave's answer). */
static unsigned mfs_leave_stub(unsigned char *p, unsigned room) {
    const unsigned n =
            psnd_stub(p, room, mfs_leave_load, sizeof(mfs_leave_load), (const void *)mfs_leave, PSND_OUT_RAX,
                      0, mfs_leave_tail, sizeof(mfs_leave_tail), X4B(pnat_base, MFS_LEAVE_RESUME));
    if (!n || n + 14u > room) {
        return 0;
    }
    return n + pview_abs_jump(p + n, X4B(pnat_base, MFS_DONE_SITE));
}
/* The end's first instruction jumps to its stub. */
static int mfs_leave_install(void) {
    DWORD old, ignored;
    unsigned char stub[PSND_STUB_ROOM];
    if (!pslot_page || memcmp(X4B(pnat_base, MFS_LEAVE_SITE), mfs_leave_head, sizeof(mfs_leave_head))) {
        return 0;
    }
    const unsigned n = mfs_leave_stub(stub, sizeof(stub));
    if (!n || !VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(pslot_page + MFS_LEAVE_STUB, 0xcc, PSND_STUB_ROOM);
    memcpy(pslot_page + MFS_LEAVE_STUB, stub, n);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    if (!psnd_unwind(MFS_LEAVE_SITE, pslot_page + MFS_LEAVE_STUB, n, 0)) {
        return 0;
    }
    const int32_t rel = (int32_t)((intptr_t)(pslot_page + MFS_LEAVE_STUB) -
                                  (intptr_t)(X4B(pnat_base, MFS_LEAVE_SITE) + 5));
    mfs_leave_patched[0] = 0xe9;
    memcpy(mfs_leave_patched + 1, &rel, 4);
    return pview_cas(MFS_LEAVE_SITE, mfs_leave_head, mfs_leave_patched, 5);
}
/* Everything of ours back that still holds what we wrote; 1 when nothing is left. */
static int mfs_uninstall(void) {
    if (mfs_enter_installed && pres_site_uninstall(MFS_ENTER_SITE, MFS_ENTER, mfs_enter_patched)) {
        mfs_enter_installed = 0;
    }
    if (mfs_raise_installed && pres_site_uninstall(MFS_RAISE_SITE, MFS_RAISE, mfs_raise_patched)) {
        mfs_raise_installed = 0;
    }
    if (mfs_leave_installed && pview_cas(MFS_LEAVE_SITE, mfs_leave_patched, mfs_leave_head, 5)) {
        mfs_leave_installed = 0;
    }
    if (mfs_done_installed && pview_cas(MFS_DONE_SITE, mfs_done_patched, mfs_done_head, 7)) {
        mfs_done_installed = 0;
    }
    if (mfs_listener_installed) {
        unsigned char original[5] = {0xe8, 0, 0, 0, 0};
        const int32_t rel = X4D(MFS_SELECT, MFS_LISTENER_SITE + 5u);
        memcpy(original + 1, &rel, 4);
        if (pview_cas(MFS_LISTENER_SITE, mfs_listener_patched, original, 5)) {
            mfs_listener_installed = 0;
        }
    }
    return !(mfs_enter_installed || mfs_leave_installed || mfs_done_installed || mfs_listener_installed ||
             mfs_raise_installed);
}
/* In the probe's frame: the frame thread, outside the manager's update and the listener's callers. The end's
 * last instruction first, since the end's stub jumps there; then the end, the listener, the presentation's
 * call. All or none. */
static void mfs_install(void) {
    if (mfs_install_tried || !pslot_page) {
        return;
    }
    mfs_install_tried = 1;
    if (!psnd_site_install(MFS_DONE_SITE, mfs_done_head, 7, MFS_DONE_STUB, mfs_leave_load, 0,
                           (const void *)mfs_leave_done, PSND_OUT_NONE, 0, mfs_done_head, 7, MFS_DONE_RESUME,
                           mfs_done_patched)) {
        mfs_why = "done_site";
        return;
    }
    mfs_done_installed = 1;
    if (!mfs_leave_install()) {
        mfs_uninstall();
        mfs_why = "leave_site";
        return;
    }
    mfs_leave_installed = 1;
    {
        unsigned char original[5] = {0xe8, 0, 0, 0, 0};
        const int32_t rel = X4D(MFS_SELECT, MFS_LISTENER_SITE + 5u);
        memcpy(original + 1, &rel, 4);
        if (!psnd_site_install(MFS_LISTENER_SITE, original, 5, MFS_LISTENER_STUB, mfs_leave_load, 0,
                               (const void *)mfs_listener, PSND_OUT_RAX, 0, mfs_leave_load, 0,
                               MFS_LISTENER_RESUME, mfs_listener_patched)) {
            mfs_uninstall();
            mfs_why = "listener_site";
            return;
        }
        mfs_listener_installed = 1;
    }
    if (!pres_site_install(MFS_RAISE_SITE, MFS_RAISE, MFS_RAISE_STUB, (void *)mfs_raise, mfs_raise_patched)) {
        mfs_uninstall();
        mfs_why = "raise_site";
        return;
    }
    mfs_raise_installed = 1;
    if (!pres_site_install(MFS_ENTER_SITE, MFS_ENTER, MFS_ENTER_STUB, (void *)mfs_enter, mfs_enter_patched)) {
        mfs_uninstall();
        mfs_why = "enter_site";
        return;
    }
    mfs_enter_installed = 1;
}
/* Once per step in the probe's frame, on every client, from gate.md_media_frame: the install, and the entries
 * whose cutscene is in neither list leave the table (the manager dropped it without its end). Answers the
 * live count. */
static int mfs_frame(void) {
    unsigned live = 0;
    if (!mfs_live()) {
        return 0;
    }
    mfs_install();
    unsigned char *const manager = mfs_manager();
    for (unsigned i = 0; i < MFS_MAX; i++) {
        if (!mfs[i].used) {
            continue;
        }
        if (!mfs_listed(manager, MFS_LIST, mfs[i].cutscene, mfs[i].id) &&
            !mfs_listed(manager, MFS_FINISHED, mfs[i].cutscene, mfs[i].id)) {
            memset(&mfs[i], 0, sizeof(mfs[i]));
            InterlockedIncrement64(&mfs_gone);
            continue;
        }
        ++live;
    }
    return (int)live;
}
/* The session's end: X4's own way again. */
static void mfs_restore(void) {
    if (!mfs_armed) {
        return;
    }
    if (!mfs_uninstall()) {
        mfs_why = "restore";
    }
    mfs_leave_done();
    memset(mfs, 0, sizeof(mfs));
    memset(&mfs_mark, 0, sizeof(mfs_mark));
    mfs_armed = 0;
}

/* ---- Status ---- */

/* mfs_status's fields hidden= to why= */
static void mfs_status_hidden(status_row *row) {
    status_i64(row, "hidden", mfs_hidden);
    status_i64(row, "shown", mfs_shown);
    status_i64(row, "cameras", mfs_cameras);
    status_i64(row, "passes", mfs_passes);
    status_key(row, "ends");
    status_append_i64(row, mfs_skipped);
    status_append_text(row, "/");
    status_append_i64(row, mfs_held);
    status_i64(row, "listener", mfs_listener_local);
    status_i64(row, "rng_moved", mfs_rng_moved);
    status_i64(row, "gone", mfs_gone);
    status_key(row, "full");
    status_append_i64(row, mfs_full);
    status_append_text(row, "/");
    status_append_i64(row, mfs_camera_full);
    status_key(row, "keys");
    status_append_i64(row, mfs_key_recorded);
    status_append_text(row, "/");
    status_append_i64(row, mfs_key_applied);
    status_append_text(row, "/");
    status_append_i64(row, mfs_key_foreign);
    status_append_text(row, "/");
    status_append_i64(row, mfs_key_unpresented);
    status_append_text(row, "/");
    status_append_i64(row, mfs_key_unfocused);
    status_append_text(row, "/");
    status_append_i64(row, mfs_key_dropped);
    status_append_text(row, "/");
    status_append_i64(row, mfs_key_masked);
    status_append_text(row, "/");
    status_append_i64(row, mfs_key_raises);
    status_text(row, "why", mfs_why);
}
/* The MD_FULLSCREEN row. */
static int mfs_status(char *out, size_t capacity) {
    unsigned live = 0, owned = 0, other = 0;
    for (unsigned i = 0; i < MFS_MAX; i++) {
        if (mfs[i].used) {
            ++live;
            owned += mfs[i].owner != 0;
            other += mfs_other(&mfs[i]);
        }
    }
    status_row row = status_begin(out, capacity);
    status_int(&row, "armed", mfs_armed);
    status_key(&row, "installed");
    status_append_int(&row, mfs_enter_installed);
    status_append_text(&row, "/");
    status_append_int(&row, mfs_leave_installed);
    status_append_text(&row, "/");
    status_append_int(&row, mfs_done_installed);
    status_append_text(&row, "/");
    status_append_int(&row, mfs_listener_installed);
    status_append_text(&row, "/");
    status_append_int(&row, mfs_raise_installed);
    status_key(&row, "live");
    status_append_uint(&row, live);
    status_append_text(&row, "/");
    status_append_uint(&row, owned);
    status_append_text(&row, "/");
    status_append_uint(&row, other);
    status_i64(&row, "seen", mfs_seen);
    status_i64(&row, "owned", mfs_owned);
    mfs_status_hidden(&row);
    return status_end(&row);
}
