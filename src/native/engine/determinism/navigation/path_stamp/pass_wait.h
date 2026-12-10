/* Path stamp, part (the C module only; Rust: list_compute.rs): the wait for the pathing pass on two
 * handles. */

/* path_release's wait for the pass (its semaphore done), the list made on the way. */
static DWORD pstamp_wait(unsigned char *manager, const unsigned char *nav_vtable, HANDLE done, DWORD ms) {
    if (!pstamp_mode || !ppar_lists_event || !(path_det_mask & PATH_DET_REFRESH_BIT) ||
        path_det_early_every || !stats.active) {
        return WaitForSingleObject(done, ms);
    }
    HANDLE either[2] = {ppar_lists_event, done};
    const DWORD first = WaitForMultipleObjects(2, either, FALSE, ms);
    if (first == WAIT_OBJECT_0 + 1) {
        ++pstamp_inline;
        return WAIT_OBJECT_0;
    } /* the pass is over and laid out nothing */
    if (first != WAIT_OBJECT_0) {
        return first;
    }
    pstamp_list(manager, nav_vtable);
    return WaitForSingleObject(done, ms);
}
