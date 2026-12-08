/* Join part: PORD, the joiner's drop of queued Path orders, and JOIN_BP, the one-shot breakpoint.
 * Included by session/join/join.h only. */

/* ---- PORD: the joiner's queued Path orders ---- */

/* native_gate_join_porders: the pathing manager keeps a list of queued Path orders that the frame's dispatch
 * swaps out under its lock and runs, each order with the Agent its key names. A load queues orders that the
 * session's frame T ran long before. The capture counts the session's list (status pord_s=), the admission's
 * end the joiner's (pord=). With the option the joiner empties its list under the lock and destroys every
 * order (pord=on:count:dropped:classes, the four commonest order vtables as RVAs with their counts). */
#define JOIN_PORD_MANAGER 0x6cf21c8u
#define JOIN_PORD_LIST 0xb8u
#define JOIN_PORD_LOCK 0x90u
#define JOIN_PORD_LOCK_IAT 0x1bc1408u /* the two imports the dispatch brackets its swap with */
#define JOIN_PORD_UNLOCK_IAT 0x1bc1410u
static int join_pord_on;
static uint64_t join_pord_count, join_pord_dropped; /* the saver's count: session/join/join_world.h */
static uint32_t join_pord_vt[4], join_pord_vtn[4];
static void join_pord_classes(uint32_t vt, uint32_t *v, uint32_t *n) {
    unsigned k = 0;
    while (k < 4 && v[k] && v[k] != vt) {
        ++k;
    }
    if (k < 4) {
        if (!v[k]) {
            v[k] = vt;
        }
        ++n[k];
    }
}
/* The list's orders counted by class, and with drop taken out of the manager: the count, -1 unreadable. */
static int64_t join_pord_walk(int drop, uint32_t *v, uint32_t *n) {
    unsigned char *m = NULL, *sentinel = NULL, *node = NULL;
    uint64_t size = 0;
    memset(v, 0, 4 * sizeof(*v));
    memset(n, 0, 4 * sizeof(*n));
    if (!join_read(X4P(JOIN_PORD_MANAGER), &m, 8) || !m || !join_read(m + JOIN_PORD_LIST, &sentinel, 8) ||
        !sentinel || !join_read(m + JOIN_PORD_LIST + 8, &size, 8) || size > 100000u) {
        return -1;
    }
    void (*lock)(void *) = NULL, (*unlock)(void *) = NULL;
    if (drop && (!join_read(X4P(JOIN_PORD_LOCK_IAT), &lock, 8) ||
                 !join_read(X4P(JOIN_PORD_UNLOCK_IAT), &unlock, 8) || !lock || !unlock)) {
        return -1;
    }
    if (drop) {
        lock(m + JOIN_PORD_LOCK);
    }
    if (!join_read(sentinel, &node, 8)) {
        if (drop) {
            unlock(m + JOIN_PORD_LOCK);
        }
        return -1;
    }
    unsigned char *first = node;
    if (drop && node != sentinel) {
        *(unsigned char **)sentinel = sentinel;
        *(unsigned char **)(sentinel + 8) = sentinel;
        *(uint64_t *)(m + JOIN_PORD_LIST + 8) = 0;
    }
    if (drop) {
        unlock(m + JOIN_PORD_LOCK);
    }
    int64_t count = 0;
    for (node = first; node && node != sentinel && count < 100000; count++) {
        unsigned char *order = NULL, *next = NULL;
        uintptr_t vt = 0;
        if (!join_read(node, &next, 8) || !join_read(node + 0x18, &order, 8)) {
            break;
        }
        if (order && join_read(order, &vt, 8) && vt > (uintptr_t)image) {
            join_pord_classes((uint32_t)(X4R(vt)), v, n);
        }
        if (drop && order) {
            ((void (*)(void *, int))(*(void ***)order)[0])(order, 1);
            ++join_pord_dropped;
        }
        node = next;
    }
    return count;
}
static void join_pord_text(char *out, size_t cap, const uint32_t *v, const uint32_t *n) {
    size_t at = 0;
    out[0] = 0;
    for (unsigned k = 0; k < 4 && v[k] && at + 24 < cap; k++) {
        at += (size_t)snprintf(out + at, cap - at, "%s%x=%u", k ? "," : "", v[k], n[k]);
    }
    if (!at) {
        snprintf(out, cap, "-");
    }
}

/* ---- JOIN_BP: a one-shot breakpoint after the admission (diagnostic) ---- */

/* native_gate_join_bp = '<hex RVA>': one int3 at that image RVA, armed at the end of the joiner's admission.
 * Its first hit, on any thread, puts the byte back, keeps the gate tick, rcx, rdx, r8, r9 and the first
 * JOIN_BP_CHAIN code addresses of the stack as RVAs, and resumes. It tells what calls a function first after
 * the admission. Status join_bp=rva:state(0 off 1 armed 2 hit 3 failed):tick:rcx:rdx:r8:r9:chain. */
#define JOIN_BP_CHAIN 14u
#define JOIN_BP_TEXT_END 0x1bc1000u
static uint32_t join_bp_rva;
static volatile LONG join_bp_state;
static unsigned char join_bp_saved;
static uint64_t join_bp_tick, join_bp_regs[4];
static uint32_t join_bp_chain[JOIN_BP_CHAIN];
static unsigned join_bp_nchain;
#ifndef JOIN_OWN_PLATFORM
static LONG CALLBACK join_bp_handler(EXCEPTION_POINTERS *e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_BREAKPOINT || !join_bp_rva) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    unsigned char *at = (unsigned char *)e->ExceptionRecord->ExceptionAddress;
    if (at != X4P(join_bp_rva)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (InterlockedCompareExchange(&join_bp_state, 2, 1) != 1) {
        /* Another thread of a parallel pass can hit the same int3 before the first restored the byte: it
         * resumes at the instruction, which is the original byte again or soon will be. */
        if (InterlockedCompareExchange(&join_bp_state, 2, 2) == 2) {
            e->ContextRecord->Rip = (DWORD64)(uintptr_t)at;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    DWORD old, ignored;
    if (VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) {
        *at = join_bp_saved;
        VirtualProtect(at, 1, old, &ignored);
    }
    FlushInstructionCache(GetCurrentProcess(), at, 1);
    CONTEXT *c = e->ContextRecord;
    join_bp_tick = stats.issued;
    join_bp_regs[0] = c->Rcx;
    join_bp_regs[1] = c->Rdx;
    join_bp_regs[2] = c->R8;
    join_bp_regs[3] = c->R9;
    join_bp_nchain = 0;
    for (unsigned k = 0; k < 0x200u && join_bp_nchain < JOIN_BP_CHAIN; k++) {
        uintptr_t v = 0;
        if (!read_local((void *)(uintptr_t)(c->Rsp + 8u * k), &v, 8)) {
            break;
        }
        if (v > (uintptr_t)X4P(0x1000u) && v < (uintptr_t)X4P(JOIN_BP_TEXT_END)) {
            join_bp_chain[join_bp_nchain++] = (uint32_t)(X4R(v));
        }
    }
    c->Rip = (DWORD64)(uintptr_t)at;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void join_bp_arm(void) {
    static PVOID handler;
    if (!join_bp_rva || join_bp_state) {
        return;
    }
    unsigned char *at = X4P(join_bp_rva);
    DWORD old, ignored;
    if (join_bp_rva < 0x1000u || join_bp_rva >= JOIN_BP_TEXT_END || !read_local(at, &join_bp_saved, 1) ||
        join_bp_saved == 0xcc || (!handler && !(handler = AddVectoredExceptionHandler(1, join_bp_handler))) ||
        !VirtualProtect(at, 1, PAGE_EXECUTE_READWRITE, &old)) {
        InterlockedExchange(&join_bp_state, 3);
        return;
    }
    InterlockedExchange(&join_bp_state, 1);
    *at = 0xcc;
    VirtualProtect(at, 1, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), at, 1);
}
#else
static void join_bp_arm(void) {
}
#endif
static void join_bp_text(char *out, size_t cap) {
    size_t at = 0;
    out[0] = 0;
    for (unsigned i = 0; i < join_bp_nchain && at + 12 < cap; i++) {
        at += (size_t)snprintf(out + at, cap - at, "%s%x", i ? "," : "", join_bp_chain[i]);
    }
    if (!join_bp_nchain) {
        snprintf(out, cap, "-");
    }
}
