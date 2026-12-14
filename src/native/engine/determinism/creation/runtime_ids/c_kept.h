/* Runtime IDs, part: the frame registers of an allocation's stack (RtlCaptureContext,
 * RtlLookupFunctionEntry, RtlVirtualUnwind). They stay C while the core has no frame walk with registers
 * (CORE-REQUESTS.md "runtime_ids", core B4b part 2); with the module in Rust the generated rust.h includes
 * this file and Rust calls them by C name. session/join/join_ids.h uses rid_frame_register too. */

/* The register (0 rsi, 1 r15, 2 rdi) of the frame that returns to X4's return_rva; NULL when none or
 * a fault. */
static void *rid_frame_register(uint32_t return_rva, int which) {
    CONTEXT c;
    RtlCaptureContext(&c);
    const DWORD64 want = (DWORD64)(uintptr_t)(X4P(return_rva));
    __try {
        for (unsigned depth = 0; depth < RID_STACK; depth++) {
            DWORD64 base = 0;
            PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, NULL);
            if (f) {
                PVOID data = NULL;
                DWORD64 establisher = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &establisher, NULL);
            } else {
                DWORD64 next = 0;
                if (!read_local((const void *)(uintptr_t)c.Rsp, &next, 8)) {
                    return NULL;
                }
                c.Rip = next;
                c.Rsp += 8;
            } /* a leaf */
            if (!c.Rip) {
                return NULL;
            }
            if (c.Rip == want) {
                return (void *)(uintptr_t)(which == 2 ? c.Rdi : which ? c.R15 : c.Rsi);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NULL;
    }
    return NULL;
}
/* From inside the allocation: unwind to the frame that returns to want; 1 with that frame's registers in
 * *c. */
static int rid_frame_at(DWORD64 want, CONTEXT *c) {
    RtlCaptureContext(c);
    for (unsigned depth = 0; depth < RID_STACK && c->Rip; depth++) {
        if (c->Rip == want) {
            return 1;
        }
        DWORD64 base = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c->Rip, &base, NULL);
        if (fn) {
            PVOID handler = NULL;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c->Rip, fn, c, &handler, &frame, NULL);
        } else {
            DWORD64 back = 0;
            if (!read_local((const void *)(uintptr_t)c->Rsp, &back, 8)) {
                return 0;
            }
            c->Rip = back;
            c->Rsp += 8;
        }
    }
    return 0;
}
