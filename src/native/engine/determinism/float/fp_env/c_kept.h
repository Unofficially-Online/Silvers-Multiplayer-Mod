/* Worker query and context visit. The write must narrow ContextFlags before SetThreadContext. */

/* A thread of X4.exe: its Win32 start address lies in the image. */
static int fpenv_is_x4_thread(HANDLE thread) {
    typedef LONG(WINAPI * query_fn)(HANDLE, int, void *, ULONG, ULONG *);
    static query_fn query;
    if (!query) {
        query = (query_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread");
    }
    void *start = NULL;
    if (!query || query(thread, 9 /* ThreadQuerySetWin32StartAddress */, &start, sizeof(start), NULL) < 0) {
        return 0;
    }
    return (unsigned char *)start >= image && (unsigned char *)start < X4P(0x6fa9000);
}
/* With the other threads suspended (pmath_freeze): read, and in 'default' set, each X4 thread's MXCSR.
 * record: keep the values found (at the arm, for the restore). */
static unsigned fpenv_visit(int write, int record) {
    unsigned changed = 0;
    fpenv_threads = 0;
    for (unsigned t = 0; t < pmath_frozen_count; t++) {
        if (!fpenv_is_x4_thread(pmath_frozen[t])) {
            continue;
        }
        CONTEXT c;
        memset(&c, 0, sizeof(c));
        c.ContextFlags = CONTEXT_CONTROL | CONTEXT_FLOATING_POINT;
        if (!GetThreadContext(pmath_frozen[t], &c)) {
            InterlockedIncrement64(&fpenv_failures);
            continue;
        }
        ++fpenv_threads;
        fpenv_count_value(c.MxCsr);
        if (record && fpenv_record_count < FPENV_MAX_RECORDS) {
            fpenv_records[fpenv_record_count++] = (fpenv_record){pmath_frozen_ids[t], c.MxCsr};
        }
        if (!write || (c.MxCsr & FPENV_CONTROL) == FPENV_TARGET) {
            continue;
        }
        c.MxCsr = fpenv_fixed(c.MxCsr);
        c.FltSave.MxCsr = c.MxCsr;
        c.ContextFlags = CONTEXT_FLOATING_POINT;
        if (SetThreadContext(pmath_frozen[t], &c)) {
            ++changed;
        } else {
            InterlockedIncrement64(&fpenv_failures);
        }
    }
    return changed;
}
