/* Installation, verification and stop-time restoration of the construction-map calls. */
/* gate.ui_plan_events(events): after gate.ui_replay (frame thread, before the first tick).
 * events: the events family is armed (else every such post is dropped on the client that made
 * it, nothing is sent). */
static int uipev_arm(int events) {
    if (uipev.installed) {
        uipev.events_on = events && (uirep_families & UIREP_FAMILY_EVENTS);
        return 1;
    }
    if (!image || !uirep_armed) {
        uipev.stage = "replay";
        return 0;
    }
    if (!uipev_pins() || uipev_state() != 0) {
        uipev.stage = "pins";
        return 0;
    }
    uipev_use_image();
    uipev.apply_ready = 1;
    if (!uipev.page) {
        uipev.page = uipev_alloc_page();
    }
    DWORD old, ignored;
    if (!uipev.page || !VirtualProtect(uipev.page, UIPEV_PAGE, PAGE_READWRITE, &old)) {
        uipev.stage = "page";
        return 0;
    }
    uipev_write_stubs(uipev.page);
    if (!VirtualProtect(uipev.page, UIPEV_PAGE, PAGE_EXECUTE_READ, &ignored) || !uipev_stubs_intact()) {
        uipev.stage = "page";
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), uipev.page, UIPEV_PAGE);
    uipev.seen = uipev.sent = uipev.dropped = uipev.applied = uipev.stale = 0;
    uipev.last = "-";
    uipev.events_on = events && (uirep_families & UIREP_FAMILY_EVENTS);
    if (!uipev_swap(1)) {
        uipev.stage = "sites";
        return 0;
    }
    uipev.installed = 1;
    uipev.stage = "armed";
    return 1;
}
/* At stop: every site back (a foreign value is left); the page stays, so a call already past
 * a site returns. */
static void uipev_restore(void) {
    if (!uipev.installed) {
        return;
    }
    if (uipev_state() == 1 && uipev_swap(0)) {
        uipev.installed = 0;
        uipev.stage = "restored";
    }
}
/* While the sites are ours, another module's pin over one reads X4's own bytes (fp_patch_view
 * in core/gate.c). */
static int uipev_overlaps(const void *source, size_t bytes) {
    const unsigned char *s = source;
    if (!uipev.installed || !image || s + bytes <= image || s >= X4P(0x6fa9000u)) {
        return 0;
    }
    for (unsigned i = 0; i < UIPEV_SITES; i++) {
        const unsigned char *p = X4P(uipev_sites[i].rva);
        if (p < s + bytes && p + 5 > s) {
            return 1;
        }
    }
    return 0;
}
static void uipev_unpatch_copy(const void *source, void *copy, size_t bytes) {
    if (!uipev_overlaps(source, bytes)) {
        return;
    }
    const unsigned char *s = source;
    unsigned char was[5];
    for (unsigned i = 0; i < UIPEV_SITES; i++) {
        const unsigned char *p = X4P(uipev_sites[i].rva);
        if (!(p < s + bytes && p + 5 > s)) {
            continue;
        }
        uipev_site_bytes(i, 0, was);
        for (unsigned j = 0; j < 5; j++) {
            if (p + j >= s && p + j < s + bytes) {
                ((unsigned char *)copy)[p + j - s] = was[j];
            }
        }
    }
}
