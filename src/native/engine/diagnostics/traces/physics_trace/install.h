/* Physics trace, part: the stub, the call and slot swaps, arm, check, restore. */

/* ---- Stub, swaps, arm, check, restore ---- */

static int32_t ptrace_rel_to(const void *target) {
    return (int32_t)((intptr_t)target - (intptr_t)(X4P(PTRACE_CALL) + 5));
}
/* 0 original, 1 ours (the stub), -1 anything else. */
static int ptrace_call_state(void) {
    unsigned char now[5];
    int32_t d;
    if (!read_local(X4P(PTRACE_CALL), now, 5) || now[0] != 0xe8) {
        return -1;
    }
    memcpy(&d, now + 1, 4);
    if (d == ptrace_rel_to(X4P(PTRACE_UPDATE))) {
        return 0;
    }
    return ptrace_stub && d == ptrace_rel_to(ptrace_stub) ? 1 : -1;
}
/* Every pinned block as X4 has it, with the call's original rel32 put back where it is ours. */
static int ptrace_pins_ok(void) {
    unsigned char copy[0x200];
    for (unsigned p = 0; p < sizeof(ptrace_pins) / sizeof(*ptrace_pins); p++) {
        unsigned rva = ptrace_pins[p].rva, size = ptrace_pins[p].size;
        if (size > sizeof(copy) || !read_local(X4P(rva), copy, size)) {
            return 0;
        }
        if (PTRACE_CALL >= rva && PTRACE_CALL + 5 <= rva + size) {
            if (ptrace_call_state() < 0) {
                return 0;
            }
            int32_t d = ptrace_rel_to(X4P(PTRACE_UPDATE));
            memcpy(copy + (PTRACE_CALL - rva) + 1, &d, 4);
        }
        if (!hash_ok(copy, size, ptrace_pins[p].sha)) {
            return 0;
        }
    }
    return 1;
}
/* A 64 KB-granular executable page within rel32 reach of the call site. */
static unsigned char *ptrace_alloc_near(unsigned site, unsigned size) {
    uintptr_t at = (uintptr_t)(X4P(site)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            uintptr_t candidate = sign < 0 ? at - distance : at + distance;
            unsigned char *p =
                    VirtualAlloc((void *)candidate, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t lo = (intptr_t)p - (intptr_t)(X4P(site) + 5),
                     hi = (intptr_t)(p + size) - (intptr_t)(X4P(site) + 5);
            if (lo >= INT32_MIN && hi <= INT32_MAX) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}
static int ptrace_write_stub(void) {
    static const unsigned char jump[6] = {0xff, 0x25, 0, 0, 0, 0};
    void *target = (void *)ptrace_update;
    DWORD old, ignored;
    if (!VirtualProtect(ptrace_stub, PTRACE_STUB_SIZE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memcpy(ptrace_stub, jump, 6);
    memcpy(ptrace_stub + 6, &target, 8);
    int ok = VirtualProtect(ptrace_stub, PTRACE_STUB_SIZE, PAGE_EXECUTE_READ, &ignored) != 0;
    FlushInstructionCache(GetCurrentProcess(), ptrace_stub, PTRACE_STUB_SIZE);
    return ok;
}
static int ptrace_stub_owned(void) {
    void *target = NULL;
    return ptrace_stub && ptrace_stub[0] == 0xff && ptrace_stub[1] == 0x25 &&
           read_local(ptrace_stub + 6, &target, 8) && target == (void *)ptrace_update;
}
static int ptrace_swap(unsigned i, void *expected, void *value) {
    unsigned char *p = X4P(ptrace_slots[i]);
    DWORD old, ignored;
    if (!VirtualProtect(p, 8, PAGE_READWRITE, &old)) {
        return 0;
    }
    void *actual = InterlockedCompareExchangePointer((void *volatile *)p, value, expected);
    VirtualProtect(p, 8, old, &ignored);
    return actual == expected;
}
static void *ptrace_hook(unsigned i) {
    return i ? (void *)ptrace_persisted : (void *)ptrace_added;
}
static int ptrace_cas_call(int32_t expected, int32_t value) {
    unsigned char e[4], v[4];
    memcpy(e, &expected, 4);
    memcpy(v, &value, 4);
    return view_cas_bytes(PTRACE_CALL + 1, e, v, 4);
}
static void ptrace_unhook(void) {
    for (unsigned i = 0; i < PTRACE_SLOTS; i++) {
        if ((ptrace_swapped & (1u << i)) && ptrace_swap(i, ptrace_hook(i), X4P(ptrace_targets[i]))) {
            ptrace_swapped &= ~(1u << i);
        }
    }
    if (ptrace_call_done && ptrace_call_state() == 1 &&
        ptrace_cas_call(ptrace_rel_to(ptrace_stub), ptrace_rel_to(X4P(PTRACE_UPDATE)))) {
        ptrace_call_done = 0;
    } else if (ptrace_call_done && ptrace_call_state() == 0) {
        ptrace_call_done = 0;
    }
}
/* Before the first admitted frame, on the UI thread, the only one that runs Scene::Step;
 * rows = 0..PTRACE_ROW_TICKS_MAX. */
static int ptrace_arm(unsigned rows) {
    if (ptrace_installed) {
        return stats.active && ptrace_row_ticks == rows;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        rows > PTRACE_ROW_TICKS_MAX) {
        return 0;
    }
    if (!world_identity_installed) {
        ptrace_stage = "needs";
        return 0;
    }
    if (!ptrace_pins_ok()) {
        ptrace_stage = "pins";
        return 0;
    }
    if (ptrace_call_state() != 0) {
        ptrace_stage = "site";
        return 0;
    }
    for (unsigned i = 0; i < PTRACE_SLOTS; i++) {
        if (*(void **)(X4P(ptrace_slots[i])) != (void *)(X4P(ptrace_targets[i]))) {
            ptrace_stage = "entry";
            return 0;
        }
    }
    if (!ptrace_list) {
        ptrace_list = VirtualAlloc(NULL, sizeof(*ptrace_list) * PTRACE_BODIES, MEM_COMMIT | MEM_RESERVE,
                                   PAGE_READWRITE);
        SESSION_BUFFER(ptrace_list);
    }
    if (!ptrace_ids) {
        ptrace_ids = VirtualAlloc(NULL, sizeof(*ptrace_ids) * PTRACE_BODIES, MEM_COMMIT | MEM_RESERVE,
                                  PAGE_READWRITE);
        SESSION_BUFFER(ptrace_ids);
    }
    if (!ptrace_step_ring) {
        ptrace_step_ring = VirtualAlloc(NULL, sizeof(*ptrace_step_ring) * PTRACE_STEP_RING,
                                        MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(ptrace_step_ring);
    }
    if (!ptrace_body_ring) {
        ptrace_body_ring = VirtualAlloc(NULL, sizeof(*ptrace_body_ring) * PTRACE_BODY_RING,
                                        MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(ptrace_body_ring);
    }
    if (!ptrace_contact_ring) {
        ptrace_contact_ring = VirtualAlloc(NULL, sizeof(*ptrace_contact_ring) * PTRACE_CONTACT_RING,
                                           MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(ptrace_contact_ring);
    }
    if (!ptrace_stub) {
        ptrace_stub = ptrace_alloc_near(PTRACE_CALL, PTRACE_STUB_SIZE);
    }
    if (!ptrace_list || !ptrace_ids || !ptrace_step_ring || !ptrace_body_ring || !ptrace_contact_ring ||
        !ptrace_stub) {
        ptrace_stage = "memory";
        return 0;
    }
    if (!ptrace_write_stub()) {
        ptrace_stage = "stub";
        return 0;
    }
    ptrace_step_rows = ptrace_body_rows = ptrace_contact_rows = 0;
    ptrace_failures = ptrace_foreign = ptrace_foreign_steps = 0;
    ptrace_steps = ptrace_native = ptrace_contacts = ptrace_stray = 0;
    ptrace_tick = UINT64_MAX;
    ptrace_tick_steps = 0;
    ptrace_restored = 0;
    memset(&ptrace_cur, 0, sizeof(ptrace_cur));
    ptrace_row_ticks = rows;
    for (unsigned i = 0; i < PTRACE_SLOTS; i++) {
        if (!ptrace_swap(i, X4P(ptrace_targets[i]), ptrace_hook(i))) {
            ptrace_unhook();
            ptrace_stage = "cas";
            return 0;
        }
        ptrace_swapped |= 1u << i;
    }
    if (!ptrace_cas_call(ptrace_rel_to(X4P(PTRACE_UPDATE)), ptrace_rel_to(ptrace_stub))) {
        ptrace_unhook();
        ptrace_stage = "cas";
        return 0;
    }
    ptrace_call_done = 1;
    ptrace_installed = 1;
    ptrace_stage = "armed";
    return 1;
}
/* After ptrace_arm, before the first admitted frame: PHYSICS_CHILD rows for ticks from..ticks. */
static int ptrace_children_arm(unsigned ticks, unsigned from) {
    if (ptrace_child_ticks) {
        return ptrace_installed && ptrace_child_ticks == ticks && ptrace_child_from == from;
    }
    if (!ptrace_installed || !stats.active || stats.issued || GetCurrentThreadId() != ui_thread || !ticks ||
        ticks > PTRACE_CHILD_TICKS_MAX || !from || from > ticks) {
        return 0;
    }
    if (!ptrace_child_ring) {
        ptrace_child_ring = VirtualAlloc(NULL, sizeof(*ptrace_child_ring) * PTRACE_CHILD_RING,
                                         MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        SESSION_BUFFER(ptrace_child_ring);
    }
    if (!ptrace_child_ring) {
        ptrace_stage = "memory";
        return 0;
    }
    ptrace_child_rows = 0;
    ptrace_child_ticks = ticks;
    ptrace_child_from = from;
    return 1;
}
/* After ptrace_arm, before the first admitted frame: PHYSICS_BODY rows for saved bodies too. */
static int ptrace_saved_arm(void) {
    if (ptrace_saved_rows) {
        return ptrace_installed;
    }
    if (!ptrace_installed || !stats.active || stats.issued || GetCurrentThreadId() != ui_thread ||
        !ptrace_row_ticks) {
        return 0;
    }
    ptrace_saved_rows = 1;
    return 1;
}
/* After ptrace_arm with rows >= 1, before the first admitted frame: body and contact rows from that tick. */
static int ptrace_from_arm(unsigned from) {
    if (ptrace_row_from != 1) {
        return ptrace_installed && ptrace_row_from == from;
    }
    if (!ptrace_installed || !stats.active || stats.issued || GetCurrentThreadId() != ui_thread || !from ||
        from > ptrace_row_ticks) {
        return 0;
    }
    ptrace_row_from = from;
    return 1;
}
static int ptrace_owned(void) {
    if (!ptrace_installed) {
        return 1;
    }
    for (unsigned i = 0; i < PTRACE_SLOTS; i++) {
        if ((ptrace_swapped & (1u << i)) && *(void **)(X4P(ptrace_slots[i])) != ptrace_hook(i)) {
            return 0;
        }
    }
    return (!ptrace_call_done || ptrace_call_state() == 1) && ptrace_stub_owned();
}
/* The per-tick check: any failure stops the gate with PTRACE_STOP_REASON. */
static int ptrace_check(void) {
    if (InterlockedCompareExchange64(&ptrace_failures, 0, 0)) {
        return 0;
    }
    const char *why = !ptrace_owned() ? "site_changed" : !ptrace_pins_ok() ? "block_changed" : NULL;
    return why ? ptrace_fail(why) : 1;
}
static void ptrace_restore(void) {
    if (!ptrace_installed) {
        return;
    }
    ptrace_unhook();
    if (!ptrace_swapped && !ptrace_call_done) {
        ptrace_installed = 0;
        ptrace_restored = 1;
    }
}
