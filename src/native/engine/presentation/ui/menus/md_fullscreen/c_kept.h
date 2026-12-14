/* MD full screen, kept C part: the near-page stubs and every write of X4 code (the end's stub on the
 * slots' near page, the five sites through pilot_present's and pilot_sound's helpers, their restore).
 * It stays C until the core offers the near-page code (RESHAPE CORE-REQUESTS.md, lane ui-b,
 * md_fullscreen); the C module includes it at the install's spot, the Rust module's shell at its end. */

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
