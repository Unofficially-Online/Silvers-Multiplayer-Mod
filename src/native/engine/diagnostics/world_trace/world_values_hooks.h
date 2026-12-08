/* World values hooks: the pins, patches and binding of the world values trace.
 * Two X4 entries jump to trampolines: a script variable's assignment and a find's result store.
 * Use it only through the world values trace, which rides on the world action trace.
 * Turn on: native_gate_world_values = true, with native_gate_world_action_manifest (diagnostic, off).
 * Limits: configure at the load only. A failed protection or cache flush is retried at the stop.
 * History: docs/native/history/world_values_hooks.md */

/* How it works.
 * Both entries start with the same five-byte store, so each becomes a jmp to its trampoline (thunk 3584 and
 * 3648, emitted with all the others at startup). The jmp is written by compare-and-swap of the entry's 8-byte
 * word. A failure of the protection change or the cache flush is kept as a bit and retried at the stop. */

/* Entry points (callers in diagnostics/world_trace/ unless named).
 *   world_values_configure()     diagnostics/world_trace/lua/world_values_lua.h (gate.world_values_config), at the load, UI thread
 *   world_values_restore()       core/gate.c at the stop: both entries back, pending repairs done
 *   world_values_pins()          here and tests/test_world_action.h
 *   world_values_pin_list        also read by tests/test_world_action.h (copies the pinned ranges) */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_world_values   diagnostic, off; needs native_gate_world_action_manifest
 *   Status: sites, patch_failures, patch_errors and the pending masks, in WORLD_VALUES_STOP
 *           (diagnostics/world_trace/lua/world_values_lua.h). */

/* ---- Pins ---- */

static const world_action_pin world_values_pin_list[] = {
        {0xced70, 184, "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36"},
        {0x10631b0, 472, "b5468455eb7534da2330706d124b3e70c1aedf137869208687e6686adfb2917d"},
        {0x1063750, 3437, "0d1c301108dac632a0163a03f309310e188c2df418a4222694fcec3ca646c056"},
        {WORLD_VALUES_ASSIGN, 1403, "0863f3019f3027b33c2cac7c05d10a8708bd0db6e04ce1e24cb4fbf3bc327391"},
        {WORLD_VALUES_CANDIDATE, 580, "31147ea3aa368fe67fca23ff4d35005584f63dcc520adc2cebba62e93b72ee84"},
        {0xb87a30, 275, "b0e683b728526d447edd027a564797983e766ca0ebba80981f857fa45f937a69"},
        {0xcd3d60, 201, "d7c57024ee3f22f900dfc41bf8616fad7438e99b4bcc2aa3147515a58f432273"},
        {0xd34980, 460, "848c9eda3883474ef766b71d69f37daa61e9dacf0c2b8bb85df0a6cd70903c1f"},
        {0xcccaa0, 764, "2cad3f743d517fcf15feb516ede74ad1e5b37dafb3e57a322a2d04ddff6a27e1"},
        {0xd16b10, 167, "08e545be47b1bbae4d80047f8cbf2c58e4cb3b1e0bf03fa522fd7542123917b2"},
        {0x14dde20, 97, "b472ced0db2e62425089baf6b0ef72b29b258f3a8a34fdabcf98b389171121b7"},
        {0x79f020, 158, "28c138f6005560a947fdddb94fdf61dfe2424eeed7a4046e74117b3298a4380c"},
        {0xc5f680, 1393, "a8c53d2bfa05d4c37acd064148a31143ae1761065cbd30f929d09f17a6bcf6d9"}};
static int world_values_pins(void) {
    if (!world_action_pins()) {
        return 0;
    }
    for (unsigned i = 0; i < sizeof(world_values_pin_list) / sizeof(*world_values_pin_list); i++) {
        const world_action_pin *p = &world_values_pin_list[i];
        if (!hash_ok(X4P(p->rva), p->size, p->sha)) {
            return 0;
        }
    }
    uintptr_t target = 0;
    return read_local(X4P(0x2c0f3c8) + 0x18, &target, 8) && target == (uintptr_t)(X4P(0xb87a30));
}

/* ---- Writing an entry ---- */

/* Entry 0 is the assignment, 1 the find's result store. */
static unsigned world_values_entry(unsigned index) {
    return index ? WORLD_VALUES_CANDIDATE : WORLD_VALUES_ASSIGN;
}
/* Injected by the tests to make protection and flush fail. */
typedef BOOL(WINAPI *world_values_protect_fn)(LPVOID, SIZE_T, DWORD, PDWORD);
typedef BOOL(WINAPI *world_values_flush_fn)(HANDLE, LPCVOID, SIZE_T);
/* A bit per entry whose flush (or protection restore) is still owed. */
static unsigned world_values_pending(unsigned flush) {
    unsigned mask = 0;
    for (unsigned i = 0; i < 2; i++) {
        if (flush ? world_values_patch_states[i].flush_pending
                  : world_values_patch_states[i].protection_pending) {
            mask |= 1u << i;
        }
    }
    return mask;
}
static void world_values_patch_failed(unsigned reason) {
    InterlockedOr(&world_values_patch_errors, (LONG)reason);
    InterlockedIncrement64(&world_values_patch_failures);
    InterlockedIncrement64(&world_values_failures);
}
/* Retries an owed protection restore and flush: 1 when nothing is owed any more. */
static int world_values_repair_with(unsigned index, world_values_protect_fn protect,
                                    world_values_flush_fn flush) {
    world_values_patch_state *state = &world_values_patch_states[index];
    unsigned char *entry = X4P(world_values_entry(index));
    DWORD ignored;
    if (state->protection_pending) {
        if (protect(entry, 8, state->protection, &ignored)) {
            state->protection_pending = 0;
        } else {
            world_values_patch_failed(WV_PATCH_REPAIR_PROTECTION);
        }
    }
    if (state->flush_pending) {
        if (flush(GetCurrentProcess(), entry, 8)) {
            state->flush_pending = 0;
        } else {
            world_values_patch_failed(WV_PATCH_REPAIR_FLUSH);
        }
    }
    return !state->protection_pending && !state->flush_pending;
}
static int world_values_repair(unsigned index) {
    return world_values_repair_with(index, VirtualProtect, FlushInstructionCache);
}
/* Compare-and-swap of an entry's 8-byte word: changed when it held expected; ok when also protected
 * and flushed. */
static world_values_swap_result world_values_swap_with(unsigned index, uint64_t expected, uint64_t value,
                                                       world_values_protect_fn protect,
                                                       world_values_flush_fn flush) {
    world_values_swap_result result = {0};
    world_values_patch_state *state = &world_values_patch_states[index];
    DWORD old, ignored;
    unsigned char *entry = X4P(world_values_entry(index));
    if (!protect(entry, 8, PAGE_EXECUTE_READWRITE, &old)) {
        world_values_patch_failed(WV_PATCH_OPEN);
        return result;
    }
    /* Keep the first original protection, so a failed restore never makes RWX the target. */
    if (!state->protection_pending) {
        state->protection = old;
    }
    state->protection_pending = 1;
    uint64_t actual =
            (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)entry, (LONG64)value, (LONG64)expected);
    result.changed = actual == expected;
    if (!result.changed) {
        world_values_patch_failed(WV_PATCH_FOREIGN);
    }
    state->flush_pending = 1;
    if (protect(entry, 8, state->protection, &ignored)) {
        state->protection_pending = 0;
    } else {
        world_values_patch_failed(WV_PATCH_PROTECTION);
    }
    if (flush(GetCurrentProcess(), entry, 8)) {
        state->flush_pending = 0;
    } else {
        world_values_patch_failed(WV_PATCH_FLUSH);
    }
    result.ok = result.changed && !state->protection_pending && !state->flush_pending;
    return result;
}
static world_values_swap_result world_values_swap(unsigned index, uint64_t expected, uint64_t value) {
    return world_values_swap_with(index, expected, value, VirtualProtect, FlushInstructionCache);
}

/* ---- Patching both entries ---- */

/* Both jmps in, or every site we changed put back: 1 when both are in. */
static int world_values_patch(world_values_swap_result (*swap)(unsigned, uint64_t, uint64_t)) {
    for (unsigned i = 0; i < 2; i++) {
        world_values_swap_result result = swap(i, world_values_original[i], world_values_patched[i]);
        if (result.changed) {
            world_values_sites |= 1u << i;
        }
        if (!result.ok) {
            /* A site whose swap succeeded is ours even when its protection or flush failed. */
            for (unsigned j = 0; j <= i; j++) {
                if (world_values_sites & (1u << j)) {
                    result = swap(j, world_values_patched[j], world_values_original[j]);
                    if (result.changed) {
                        world_values_sites &= ~(1u << j);
                    }
                }
            }
            return 0;
        }
    }
    return 1;
}

/* ---- The jumps ---- */

/* Reads both original words, checks their five-byte store and builds the jmp words. */
static int world_values_prepare(void) {
    const unsigned char prefix[5] = {0x48, 0x89, 0x5c, 0x24, 0x10};
    for (unsigned i = 0; i < 2; i++) {
        unsigned entry = world_values_entry(i), offset = 3584 + i * 64;
        intptr_t distance = (intptr_t)(thunk + offset + 32) - (intptr_t)(X4P(entry) + 5);
        if (distance < INT32_MIN || distance > INT32_MAX || !thunk_slot_ready(offset) ||
            !read_local(X4P(entry), &world_values_original[i], 8) ||
            memcmp(&world_values_original[i], prefix, 5)) {
            return 0;
        }
        world_values_patched[i] = world_values_original[i];
        unsigned char *patch = (unsigned char *)&world_values_patched[i];
        patch[0] = 0xe9;
        int32_t relative = (int32_t)distance;
        memcpy(patch + 1, &relative, 4);
    }
    return 1;
}

/* ---- Restore ---- */

/* Closes admission, keeps the peak of open calls, puts both words back and pays what is owed. */
static void world_values_restore_using(world_values_swap_result (*swap)(unsigned, uint64_t, uint64_t),
                                       int (*repair)(unsigned)) {
    AcquireSRWLockExclusive(&world_values_lock);
    world_values_closing = 1;
    world_values_enabled = 0;
    if (world_values_open > world_values_restore_open) {
        world_values_restore_open = world_values_open;
    }
    for (unsigned i = 0; i < 2; i++) {
        if (world_values_sites & (1u << i)) {
            world_values_swap_result result = swap(i, world_values_patched[i], world_values_original[i]);
            if (result.changed) {
                world_values_sites &= ~(1u << i);
            }
        }
        if (world_values_patch_states[i].protection_pending || world_values_patch_states[i].flush_pending) {
            repair(i);
        }
    }
    ReleaseSRWLockExclusive(&world_values_lock);
}
static void world_values_restore(void) {
    world_values_restore_using(world_values_swap, world_values_repair);
}

/* ---- The binding to this run ---- */

/* Set once at the first configure (UI thread); a reload's configure only checks it. */
static struct {
    int valid;
    uintptr_t image, thunk;
    uint64_t options, started;
    unsigned slot, port;
    char token[33], digest[65];
} world_values_binding;
static void world_values_bind(void) {
    world_values_binding.image = (uintptr_t)image;
    world_values_binding.thunk = (uintptr_t)thunk;
    world_values_binding.options = boot_options;
    world_values_binding.started = boot_started;
    world_values_binding.slot = stats.slot;
    world_values_binding.port = remote_port;
    memcpy(world_values_binding.token, secret, sizeof(secret));
    memcpy(world_values_binding.digest, initial_state_digest, sizeof(initial_state_digest));
    world_values_binding.valid = 1;
}
static int world_values_bound(void) {
    return world_values_binding.valid && boot_mode && world_values_binding.image == (uintptr_t)image &&
           world_values_binding.thunk == (uintptr_t)thunk && world_values_binding.options == boot_options &&
           world_values_binding.started == boot_started && world_values_binding.slot == stats.slot &&
           world_values_binding.port == remote_port &&
           !memcmp(world_values_binding.token, secret, sizeof(secret)) &&
           !memcmp(world_values_binding.digest, initial_state_digest, sizeof(initial_state_digest));
}

/* ---- Configure ---- */

/* First call: pins, jmps, binding and the unknown owner callback. A reload's call only checks them. */
static int world_values_configure_using(int (*pins)(void), int (*prepare)(void),
                                        world_values_swap_result (*swap)(unsigned, uint64_t, uint64_t)) {
    if (GetCurrentThreadId() != ui_thread) {
        return 0;
    }
    AcquireSRWLockExclusive(&world_values_lock);
    int ok = stats.active && !world_values_closing;
    if (world_values_started) {
        ok = ok && world_values_bound() && world_values_enabled && world_values_sites == 3 &&
             !world_values_failures && !world_values_dropped && world_action_started &&
             world_action_enabled && !world_action_closing && !world_action_failures &&
             !world_action_dropped && world_action_unknown_callback == world_values_unknown_capture &&
             !world_values_patch_failures && !world_values_pending(0) && !world_values_pending(1);
        for (unsigned i = 0; ok && i < 2; i++) {
            uint64_t actual;
            ok = read_local(X4P(world_values_entry(i)), &actual, 8) && actual == world_values_patched[i] &&
                 thunk_slot_ready(3584 + i * 64);
        }
    } else {
        ok = ok && boot_mode && !boot_phase && !stats.issued && world_action_started &&
             world_action_enabled && !world_action_closing && pins() && prepare();
        if (ok) {
            world_values_started = 1;
            ok = world_values_patch(swap);
            if (ok) {
                world_values_bind();
                world_values_enabled = 1;
                world_action_unknown_callback = world_values_unknown_capture;
            } else {
                world_values_closing = 1;
            }
        }
    }
    ReleaseSRWLockExclusive(&world_values_lock);
    return ok;
}
static int world_values_configure(void) {
    return world_values_configure_using(world_values_pins, world_values_prepare, world_values_swap);
}
