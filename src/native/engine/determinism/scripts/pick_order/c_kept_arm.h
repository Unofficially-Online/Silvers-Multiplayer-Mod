/* Pick order, kept C part (included by pick_order.h in the C build and by rust.h in the Rust build): the
 * arming, the per-tick ownership and check. They read and write the Rust state by its C names.
 * RESHAPE CORE-REQUESTS: pick_order. */

/* Before the snapshot load and the first admitted frame, on the MoveWorker; a rerun with the same mode is
 * accepted. */
static int po_arm(int mode) {
    if (po_installed) {
        return stats.active && po_mode == mode;
    }
    if (mode != PO_OBSERVE && mode != PO_CANONICAL) {
        po_stage = "mode";
        return 0;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    for (unsigned i = 0; i < PO_TARGETS; i++) {
        if (po_state_of(i) != 0) {
            po_stage = "pins";
            return 0;
        }
    }
    if (!po_pins()) {
        po_stage = "pins";
        return 0;
    }
    if (!po_ring) {
        po_ring = VirtualAlloc(NULL, sizeof(po_row_t) * PO_RING, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(po_ring);
    }
    if (!po_page) {
        po_page = po_alloc_page();
    }
    if (!po_ring || !po_page) {
        po_stage = "page";
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(po_page, 0x1000, PAGE_READWRITE, &old)) {
        po_stage = "page";
        return 0;
    }
    for (unsigned i = 0; i < PO_TARGETS; i++) {
        po_write_stub(po_page + PO_STUB * i, i);
    }
    if (!VirtualProtect(po_page, 0x1000, PAGE_EXECUTE_READ, &ignored)) {
        po_stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), po_page, 0x1000);
    if (!po_unwind()) {
        po_stage = "unwind";
        return 0;
    }
    po_picks = po_moved = po_small = 0;
    po_rows = 0;
    po_failures = 0;
    po_restored = 0;
    po_mode = mode;
    po_installed = 1;
    for (unsigned i = 0; i < PO_TARGETS; i++) {
        unsigned char patch[5] = {0xe9};
        int32_t d = po_rel(i);
        memcpy(patch + 1, &d, 4);
        if (!view_cas_bytes(po_targets[i].rva, po_targets[i].orig, patch, 5)) {
            po_stage = "cas";
            po_restore();
            po_installed = 0;
            po_mode = PO_OFF;
            return 0;
        }
        po_done |= 1u << i;
    }
    po_stage = "armed";
    return 1;
}
static int po_owned(void) {
    for (unsigned i = 0; i < PO_TARGETS; i++) {
        if ((po_done >> i) & 1u) {
            unsigned char want[PO_STUB];
            po_write_stub(want, i);
            if (po_state_of(i) != 1 || memcmp(po_page + PO_STUB * i, want, PO_STUB)) {
                return 0;
            }
        }
    }
    return 1;
}
static int po_check(void) {
    if (InterlockedCompareExchange64(&po_failures, 0, 0)) {
        return 0;
    }
    const char *why = !po_owned() ? "site_changed" : !po_pins() ? "block_changed" : NULL;
    if (why) {
        po_stage = why;
        InterlockedIncrement64(&po_failures);
        return 0;
    }
    return 1;
}
