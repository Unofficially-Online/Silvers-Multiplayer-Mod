/* Pilot present, part: a fault inside a scope: what it was, how the code got there, and everything back. */

/* ---- What a fault was and how the code got there ---- */

static void pres_fault_describe(const EXCEPTION_POINTERS *info) {
    const CONTEXT *c = info->ContextRecord;
    const EXCEPTION_RECORD *e = info->ExceptionRecord;
    uintptr_t base = (uintptr_t)image, at = (uintptr_t)e->ExceptionAddress;
    int n = snprintf(
            pres_fault_detail, sizeof(pres_fault_detail),
            "addr=%llx write=%llu rcx=%llx rdx=%llx rbx=%llx rsi=%llx rdi=%llx r8=%llx r9=%llx chain=",
            e->NumberParameters > 1 ? (unsigned long long)e->ExceptionInformation[1] : 0ull,
            e->NumberParameters > 0 ? (unsigned long long)e->ExceptionInformation[0] : 0ull,
            (unsigned long long)c->Rcx, (unsigned long long)c->Rdx, (unsigned long long)c->Rbx,
            (unsigned long long)c->Rsi, (unsigned long long)c->Rdi, (unsigned long long)c->R8,
            (unsigned long long)c->R9);
    CONTEXT walk = *c;
    (void)at;
    for (unsigned frame = 0;
         frame < PRES_CHAIN_MAX && n > 0 && (size_t)n < sizeof(pres_fault_detail) && walk.Rip; frame++) {
        uintptr_t rip = (uintptr_t)walk.Rip;
        int more = rip >= base && X4RB(base, rip) < VPL_IMAGE_SPAN
                           ? snprintf(pres_fault_detail + n, sizeof(pres_fault_detail) - (size_t)n, "%s%llx",
                                      frame ? ">" : "", (unsigned long long)(X4RB(base, rip)))
                           : snprintf(pres_fault_detail + n, sizeof(pres_fault_detail) - (size_t)n, "%s@%llx",
                                      frame ? ">" : "", (unsigned long long)rip);
        if (more < 0) {
            break;
        }
        n += more;
        DWORD64 module = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(walk.Rip, &module, NULL);
        if (fn) {
            PVOID handler = NULL;
            DWORD64 frame_base = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, module, walk.Rip, fn, &walk, &handler, &frame_base, NULL);
        } else {
            DWORD64 back = 0;
            if (!read_local((const void *)(uintptr_t)walk.Rsp, &back, 8)) {
                break;
            }
            walk.Rip = back;
            walk.Rsp += 8;
        }
    }
}
static int pres_fault_filter(EXCEPTION_POINTERS *info, const char *entry) {
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    uintptr_t at = (uintptr_t)info->ExceptionRecord->ExceptionAddress, base = (uintptr_t)image;
    snprintf(pres_fault_text, sizeof(pres_fault_text), "%s_fault:%llx", entry,
             (unsigned long long)(at >= base && X4RB(base, at) < VPL_IMAGE_SPAN ? X4RB(base, at) : at));
    pres_fault_describe(info);
    return EXCEPTION_EXECUTE_HANDLER;
}

/* ---- After a fault ---- */

static void pres_stop(void);
/* After a fault nothing presents any more: every byte back now, on this thread. */
static void pres_fault_stop(void) {
    InterlockedIncrement64(&pres_faults);
    pres_stop_presenting(pres_fault_text);
    pres_leave();
    pres_paused = 0;
    pres_stop();
}
