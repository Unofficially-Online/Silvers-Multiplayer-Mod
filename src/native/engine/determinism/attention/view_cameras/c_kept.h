/* View cameras, kept C part (the C module includes it at vcam_frame_register's spot, rust.h in the
 * Rust build): the walk up the stack by RtlCaptureContext / RtlLookupFunctionEntry / RtlVirtualUnwind to
 * the image frame that returns to a shot's site, and its rbx or r14 there. The Rust core has no
 * frame-register walk yet (B4b "frame walks", CORE-REQUESTS.md "attention lane,
 * determinism/attention/view_cameras"); the Rust calls it by import. */

/* A non-volatile register of the image frame that returns to `site`: the shot of the function that asked. */
static void *vcam_frame_register(uint32_t site, int r14) {
    if (vcam_frame_override) {
        return vcam_frame_override(site, r14);
    }
    CONTEXT c;
    RtlCaptureContext(&c);
    for (unsigned i = 0; i < 48 && c.Rip; i++) {
        if (c.Rip == (DWORD64)(uintptr_t)(X4P(site))) {
            return (void *)(uintptr_t)(r14 ? c.R14 : c.Rbx);
        }
        DWORD64 base = 0;
        PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        /* A leaf: its return address is on top. */
        if (!entry) {
            DWORD64 back = 0;
            if (!read_local((void *)(uintptr_t)c.Rsp, &back, 8)) {
                return NULL;
            }
            c.Rip = back;
            c.Rsp += 8;
            continue;
        }
        void *handler = NULL;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, entry, &c, &handler, &establisher, NULL);
    }
    return NULL;
}
