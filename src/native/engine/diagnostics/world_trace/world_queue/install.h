/* World queue, part: pins, patching the three entries, the forwarder's unwind data, configure, ready. */

/* ---- Pins ---- */

/* The flight control model order and Agent::SetFlightControlModel; transition_hooks.h checks them too. */
static int world_queue_model_pins(void) {
    return hash_ok(X4P(0xeac900), 94, "b646fbc88682b1d2c94cc22b2feeb2acb7c50881a8a84e9154f12505d28579a5") &&
           hash_ok(X4P(0xe979d0), 14, "22550dfdea5fb4c9914cf2f22613a65353fd3e1bdd23f9ac64cd7634e7889249") &&
           hash_ok(X4P(0xe87cf0), 1124, "c9d5c8e4b36b4814dc9bf479faa0c8921aeaf4904465cb827f4f4a0634779f5b") &&
           *(void **)(X4P(0x2c51c40)) == X4P(0xe979d0);
}
/* The three hooked functions, the order code they reach, and the load-state pins. */
static int world_queue_pins(void) {
    return ai_full_layout_verified && world_queue_phase_pins() && world_queue_model_pins() &&
           hash_ok(X4P(WORLD_QUEUE_ENQUEUE), 245,
                   "2b270bde3dbf64151f2a3d69077f5dc90efd758101981317fcdc05decfcbe9dd") &&
           hash_ok(X4P(WORLD_QUEUE_APPEND), 141,
                   "4acf143b3200d1632cd984d9881f2a43a07d3d6786059c4dd0d8659821dbbc9e") &&
           hash_ok(X4P(0xeadf30), 142, "5b340dfed542b9b2deed1aee352bfe20627adebd7d33ab4a8d1bd45c684d30c7") &&
           hash_ok(X4P(0xeaa6f0), 109, "3585026bc4afdb07fa3d1af3488c353d92cf47ec4da0da825cdab13fb5c33c6d") &&
           hash_ok(X4P(0xe98000), 60, "8bcc56a748535ef501b6b7f548d6fbbe3cd5b27d5212b13d428d24be2075b2b0") &&
           hash_ok(X4P(0xea17a0), 201, "c7e5c22502b78acc05a12b166b00c5517a912c3e37a9681427c1a416e2a2143f") &&
           hash_ok(X4P(0x6e1940), 117, "7aed6fcc09f036f63d30c9a911cd5ed6ac2d29196f941e43d83ac6672b15bb9c") &&
           hash_ok(X4P(0x6e19c0), 117, "e6dcc2456175a5644c6ae5c3199aa82828362c56694f697a3c236347302054e2") &&
           hash_ok(X4P(0x6e1a40), 117, "8fdae13e962b99704cf27a1182e27f416d2cd1274d04bfcceee36e8e0325e471") &&
           hash_ok(X4P(0xe98040), 55, "8918662a034aeabfdc63810686cfd906f906d8d41581e9141fcb79d79d59c764") &&
           hash_ok(X4P(0xe980b0), 11, "a1acc045188cbd2be1b9461a03c2e4f4bc10aab8ee9e90992d983e6e559c3d04") &&
           hash_ok(X4P(0xe980c0), 11, "091619c74c9e3f6a05ea5577e8456e30c24de25f8d527632cd5bd6fc2c57a8f3") &&
           hash_ok(X4P(0xe980d0), 11, "11294c3dfd93488ff2aa33caad79a92019de81142a348f6a8739eaa62af9e3b8") &&
           hash_ok(X4P(0xe89f10), 382, "122cfef79d4d41f3c350c46f35d352019dca1bd58cbe93e2f8a4511318beb99f") &&
           hash_ok(X4P(0xeace40), 785, "475eca6da99a7a143f3f4ceb4ece14b45c36bbbbee2cb624a1c268d8cc062818") &&
           hash_ok(X4P(0x10631b0), 472, "b5468455eb7534da2330706d124b3e70c1aedf137869208687e6686adfb2917d") &&
           hash_ok(X4P(0x1066ba0), 613, "ab00b7598d2b6cce00d9d0135844f47bd2c9a94d9a9fcc1cf9508a994a8d9434") &&
           hash_ok(X4P(0x106d5b1), 40, "98cec6c522690356d88f9c9b8be8ef9e0cd59054dc9c2ea9db26b123bcd5b154");
}

/* ---- Patching and restore ---- */

/* Compare-and-swap of an entry's 8-byte word: 1 when it held expected. */
static int world_queue_swap(unsigned site, uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    unsigned char *entry = X4P(world_queue_entries[site]);
    if (!VirtualProtect(entry, 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual =
            (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)entry, (LONG64)value, (LONG64)expected);
    VirtualProtect(entry, 8, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), entry, 8);
    return actual == expected;
}
/* Closes admission first, keeps the peak of open calls, then puts the entry words back. */
static void world_queue_restore(void) {
    AcquireSRWLockExclusive(&world_queue_lock);
    world_queue_restoring = 1;
    InterlockedExchange(&world_queue_enabled, 0);
    if (world_queue_open > world_queue_restore_open) {
        world_queue_restore_open = world_queue_open;
    }
    ReleaseSRWLockExclusive(&world_queue_lock);
    for (unsigned i = 0; i < 3; i++) {
        if ((world_queue_sites & (1u << i)) &&
            world_queue_swap(i, world_queue_patched[i], world_queue_original[i])) {
            world_queue_sites &= ~(1u << i);
        }
    }
}
/* All three in, or the ones already in put back. */
static int world_queue_patch(int (*swap)(unsigned, uint64_t, uint64_t)) {
    for (unsigned i = 0; i < 3; i++) {
        if (!swap(i, world_queue_original[i], world_queue_patched[i])) {
            for (unsigned j = 0; j < i; j++) {
                if (swap(j, world_queue_patched[j], world_queue_original[j])) {
                    world_queue_sites &= ~(1u << j);
                }
            }
            return 0;
        }
        world_queue_sites |= 1u << i;
    }
    return 1;
}

/* ---- The trampolines, for the tests ---- */

/* An independent emitter of the three trampolines, used only by the test harness. */
static __attribute__((unused)) int world_queue_emit(unsigned char *trampoline, unsigned char *dispatch,
                                                    unsigned char *entry, void *target, unsigned site) {
    if (site > 2) {
        return 0;
    }
    if (site == 2) {
        const unsigned char call[8] = {0x48, 0x8b, 0x01, 0xff, 0x50, 0x08, 0x48, 0x8b};
        if (memcmp(entry, call, 8)) {
            return 0;
        }
        /* A real call, so the append inside it sees an exact return address.
         * Its stack frame has registered unwind data. */
        const unsigned char forward[15] = {0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 0x01, 0xff,
                                           0x50, 0x08, 0x48, 0x83, 0xc4, 0x28, 0xc3};
        const unsigned char unwind[8] = {1, 4, 1, 0, 4, 0x42, 0, 0};
        memcpy(trampoline, forward, sizeof(forward));
        memcpy(trampoline + 16, unwind, sizeof(unwind));
        memcpy(dispatch, &target, 8);
        return 1; /* resident RIP-relative CALL pointer */
    } else {
        const unsigned char prefix[5] = {0x48, 0x89, 0x5c, 0x24, site ? 0x08 : 0x10};
        if (memcmp(entry, prefix, 5)) {
            return 0;
        }
        memcpy(trampoline, entry, 5);
        trampoline[5] = 0xff;
        trampoline[6] = 0x25;
        memset(trampoline + 7, 0, 4);
        void *next = entry + 5;
        memcpy(trampoline + 11, &next, 8);
    }
    dispatch[0] = 0xff;
    dispatch[1] = 0x25;
    memset(dispatch + 2, 0, 4);
    memcpy(dispatch + 6, &target, 8);
    return 1;
}

/* ---- The forwarder and the jumps ---- */

/* Registers the dispatch forwarder's unwind data once for this thunk page. */
static int world_queue_register_unwind(BOOLEAN(WINAPI *add)(PRUNTIME_FUNCTION, DWORD, DWORD64)) {
    if (world_queue_forward_base) {
        return world_queue_forward_base == (DWORD64)(uintptr_t)thunk;
    }
    memset(&world_queue_forward_unwind, 0, sizeof(world_queue_forward_unwind));
    world_queue_forward_unwind.BeginAddress = 2688;
    world_queue_forward_unwind.EndAddress = 2703;
    world_queue_forward_unwind.UnwindData = 2704;
    if (!add(&world_queue_forward_unwind, 1, (DWORD64)(uintptr_t)thunk)) {
        return 0;
    }
    world_queue_forward_base = (DWORD64)(uintptr_t)thunk;
    return 1;
}
/* Builds the patched words: a jmp for enqueue and append, a call through a pointer for the dispatch. */
static int world_queue_prepare_hooks(void) {
    intptr_t distances[3];
    for (unsigned i = 0; i < 3; i++) {
        distances[i] = (intptr_t)(thunk + 2592 + i * 64) -
                       (intptr_t)(X4P(world_queue_entries[i]) + (i == 2 ? 6 : 5));
        if (distances[i] < INT32_MIN || distances[i] > INT32_MAX) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        if (!thunk_slot_ready(2560 + i * 64)) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        memcpy(&world_queue_original[i], X4P(world_queue_entries[i]), 8);
        world_queue_patched[i] = world_queue_original[i];
        unsigned char *patch = (unsigned char *)&world_queue_patched[i];
        int32_t relative = (int32_t)distances[i];
        if (i == 2) {
            patch[0] = 0xff;
            patch[1] = 0x15;
            memcpy(patch + 2, &relative, 4);
        } /* native return stays eacf66 */
        else {
            patch[0] = 0xe9;
            memcpy(patch + 1, &relative, 4);
        }
    }
    return world_queue_register_unwind(RtlAddFunctionTable);
}

/* ---- Configure and ready ---- */

/* Before the load, with the early watch list: pins, TLS slot, patches. A repeat only reports the state. */
static int world_queue_configure(void) {
    if (world_queue_started) {
        return world_queue_sites == 7 && world_queue_enabled;
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !world_trace_early || !world_queue_pins()) {
        return 0;
    }
    if (world_queue_dispatch_tls == TLS_OUT_OF_INDEXES) {
        world_queue_dispatch_tls = TlsAlloc();
    }
    if (world_queue_dispatch_tls == TLS_OUT_OF_INDEXES || !world_queue_prepare_hooks()) {
        return 0;
    }
    world_queue_phase_verified = 1;
    world_queue_started = 1;
    if (!world_queue_patch(world_queue_swap)) {
        return 0;
    }
    AcquireSRWLockExclusive(&world_queue_lock);
    world_queue_restoring = 0;
    InterlockedExchange(&world_queue_enabled, 1);
    ReleaseSRWLockExclusive(&world_queue_lock);
    return 1;
}
/* Events complete so far, in order. */
static unsigned world_queue_ready(void) {
    unsigned cap = (unsigned)(world_queue_count > WORLD_QUEUE_MAX ? WORLD_QUEUE_MAX : world_queue_count),
             ready = 0;
    while (ready < cap && InterlockedCompareExchange(&world_queue_events[ready].complete, 0, 0)) {
        ++ready;
    }
    return ready;
}
