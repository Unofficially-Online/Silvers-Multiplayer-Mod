/* Creation trace, part: pins, hook swaps, configure, restore. */

/* ---- Pins, hook swaps, configure, restore ---- */

/* Every patched word still ours. */
static int creation_hooks_owned(void) {
    int ok = 1;
    AcquireSRWLockShared(&creation_lock);
    if (creation_owned != (1u << CREATION_HOOK_COUNT) - 1) {
        ok = 0;
    }
    for (unsigned i = 0; ok && i < CREATION_HOOK_COUNT; i++) {
        unsigned char actual[16];
        const creation_patch_contract *p = &creation_patch_contracts[i];
        if (!read_local(X4P(p->word), actual, p->width) ||
            memcmp(actual, creation_patched_words[i], p->width)) {
            ok = 0;
        }
    }
    ReleaseSRWLockShared(&creation_lock);
    return ok;
}
static int creation_pins_valid(void) {
    for (unsigned i = 0; i < sizeof(creation_pins) / sizeof(*creation_pins); i++) {
        const creation_pin *p = &creation_pins[i];
        if (!hash_ok(X4P(p->rva), p->length, p->sha256)) {
            return 0;
        }
    }
    for (unsigned i = 0; i < CREATION_HOOK_COUNT; i++) {
        const creation_patch_contract *p = &creation_patch_contracts[i];
        unsigned size = p->prefix > p->width ? p->prefix : p->width;
        if (memcmp(X4P(p->word), p->expected, size) || !thunk_slot_ready(p->thunk)) {
            return 0;
        }
    }
    return 1;
}
/* Lock held. A failed protection restore or flush is counted apart from the swap: a rollback keeps a word it
 * changed. */
typedef BOOL(WINAPI *creation_protect_fn)(LPVOID, SIZE_T, DWORD, PDWORD);
typedef BOOL(WINAPI *creation_flush_fn)(HANDLE, LPCVOID, SIZE_T);
static int creation_swap_using(unsigned index, const uint64_t *expected, const uint64_t *desired,
                               int *changed, creation_protect_fn protect, creation_flush_fn flush) {
    const creation_patch_contract *p = &creation_patch_contracts[index];
    DWORD old, ignored;
    *changed = 0;
    if (!protect(X4P(p->word), p->width, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    if (p->width == 8) {
        uint64_t found = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(p->word)),
                                                                (LONG64)desired[0], (LONG64)expected[0]);
        *changed = found == expected[0];
    } else {
        unsigned __int128 a, b;
        memcpy(&a, expected, 16);
        memcpy(&b, desired, 16);
        unsigned __int128 found = __sync_val_compare_and_swap((unsigned __int128 *)(X4P(p->word)), a, b);
        *changed = found == a;
    }
    int protected_ok = protect(X4P(p->word), p->width, old, &ignored) != 0;
    int flushed = flush(GetCurrentProcess(), X4P(p->word), p->width) != 0;
    return *changed && protected_ok && flushed;
}
static int creation_swap(unsigned index, const uint64_t *expected, const uint64_t *desired, int *changed) {
    return creation_swap_using(index, expected, desired, changed, VirtualProtect, FlushInstructionCache);
}
typedef int (*creation_swap_fn)(unsigned, const uint64_t *, const uint64_t *, int *);
static void creation_restore_using(creation_swap_fn change) {
    InterlockedExchange(&creation_window, 0);
    AcquireSRWLockExclusive(&creation_lock);
    creation_closing = 1;
    InterlockedExchange(&creation_enabled, 0);
    creation_rng_stop_locked();
    if (creation_selected.state && (!creation_selected.a_closed || !creation_selected.b_closed)) {
        creation_error_locked(CREATION_E_SCOPE);
    }
    if (creation_open > creation_restore_open) {
        creation_restore_open = creation_open;
    }
    for (unsigned i = CREATION_HOOK_COUNT; i > 0; i--) {
        unsigned index = i - 1;
        if (!(creation_owned & (1u << index))) {
            continue;
        }
        int changed = 0;
        int ok = change(index, creation_patched_words[index], creation_original_words[index], &changed);
        if (changed) {
            creation_owned &= ~(1u << index);
        }
        if (!ok) {
            ++creation_restore_failures;
            creation_error_locked(CREATION_E_OWNERSHIP);
        }
    }
    ReleaseSRWLockExclusive(&creation_lock);
}
static void creation_restore(void) {
    creation_restore_using(creation_swap);
}
static int creation_configure_using(const char *manifest, size_t length, creation_swap_fn change) {
    if (!manifest || length != sizeof(CREATION_MANIFEST) - 1 || memcmp(manifest, CREATION_MANIFEST, length)) {
        return 0;
    }
    /* The NPC execution, pilot and deadline stacks have no closure for an abnormal exit (off here). */
    if (!change || (boot_options & ((1ULL << 47) | (1ULL << 48) | (1ULL << 49)))) {
        return 0;
    }
    if (spawn_rng_installed) {
        return 0; /* native_gate_spawn_rng owns the Generate entry word */
    }
    if (InterlockedCompareExchange(&creation_started, 0, 0)) {
        return creation_enabled && !creation_closing && creation_hooks_owned();
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread ||
        !registry_md_installed || !registry_origin_enabled || !world_identity_installed ||
        !IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE128) || !creation_pins_valid() ||
        !thunk_unwind_prepare(3456)) {
        return 0;
    }
    for (unsigned i = 0; i < CREATION_HOOK_COUNT; i++) {
        const creation_patch_contract *p = &creation_patch_contracts[i];
        unsigned at = p->call_offset ? p->call_offset : 0;
        unsigned target = p->thunk + (p->call_offset ? 0 : 32);
        intptr_t distance = (intptr_t)(thunk + target) - (intptr_t)(X4P(p->word) + at + 5);
        if (distance < INT32_MIN || distance > INT32_MAX) {
            return 0;
        }
        memcpy(creation_original_words[i], X4P(p->word), p->width);
        memcpy(creation_patched_words[i], creation_original_words[i], 16);
        unsigned char *word = (unsigned char *)creation_patched_words[i];
        if (!p->call_offset) {
            word[0] = 0xe9;
        }
        int32_t rel = (int32_t)distance;
        memcpy(word + at + 1, &rel, 4);
    }
    AcquireSRWLockExclusive(&creation_lock);
    creation_started = 1;
    int ok = stats.active && !creation_closing;
    for (unsigned i = 0; ok && i < CREATION_HOOK_COUNT; i++) {
        int changed = 0;
        ok = change(i, creation_original_words[i], creation_patched_words[i], &changed);
        if (changed) {
            creation_owned |= 1u << i;
        }
    }
    if (ok) {
        InterlockedExchange(&creation_enabled, 1);
    } else {
        creation_error_locked(CREATION_E_OWNERSHIP);
    }
    ReleaseSRWLockExclusive(&creation_lock);
    if (!ok) {
        creation_restore();
    }
    return ok;
}
static int creation_configure(const char *manifest, size_t length) {
    return creation_configure_using(manifest, length, creation_swap);
}
