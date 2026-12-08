/* Runtime IDs, part: Remove's hook, pins, install, and the arm. */

/* ---- Remove hook, pins, install ---- */

/* Remove's entry. A local slot goes back on its list; a shared one comes off the tail again, nothing
 * recycles. Recursive critical section. */
static uint64_t rid_remove_call(rid_remove_fn original, void *map, uint64_t id) {
    const uint32_t slot = (uint32_t)id & 0x1ffffffu;
    if (InterlockedCompareExchange(&rid_removes_on, 0, 0) && rid_sealed && slot && map == (void *)rid_map()) {
        rid_remove_note(id, __builtin_return_address(0));
    }
    if (!InterlockedCompareExchange(&rid_active, 0, 0) || !slot || map != (void *)rid_map()) {
        return original(map, id);
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)((unsigned char *)map + 0x10);
    EnterCriticalSection(lock);
    rid_local_t *list = rid_local_of(slot);
    uint64_t removed;
    if (list) {
        rid_fields_t shared;
        rid_local_in(map, list, &shared);
        removed = original(map, id);
        rid_local_out(map, list, &shared);
        if (removed & 0xffu) {
            ++list->frees;
        }
    } else {
        removed = original(map, id);
        if ((removed & 0xffu) && *(volatile uint32_t *)((unsigned char *)map + RID_F_TAIL) == slot) {
            volatile uint64_t *p = rid_slot(map, slot);
            const uint32_t prev = p ? (uint32_t)*p : 0u;
            volatile uint64_t *q = prev ? rid_slot(map, prev) : NULL;
            if (q) {
                *q &= 0xffffffffULL;
                *(volatile uint32_t *)((unsigned char *)map + RID_F_TAIL) = prev;
                *(volatile uint32_t *)((unsigned char *)map + RID_F_FREE) -= 1u;
                InterlockedIncrement64(&rid_dropped);
            } else {
                rid_fail("remove_tail");
            }
        } else if (removed & 0xffu) {
            rid_fail("remove_not_tail");
        }
    }
    LeaveCriticalSection(lock);
    return removed;
}
static uint64_t rid_remove(void *map, uint64_t id) {
    return rid_remove_call(rid_remove_native ? rid_remove_native
                                             : (rid_remove_fn)(void *)(thunk + RID_REMOVE_THUNK),
                           map, id);
}
#ifdef RID_OWN_PLATFORM
static int rid_pins(void);
static int rid_swap(uint64_t expected, uint64_t value);
static int rid_install(void);
#else
static int rid_pins(void) {
    return hash_ok(X4P(0xcc228), 260,
                   "160c9a5f794275df134c21359996420b316e8f1eee68a5cf794451fd71c172b9") && /* AssignNewID past the entry word */
           hash_ok(X4P(0xcc500), 353,
                   "b512d37e15c7d8d1e3deba7ae50e18cf3b94e93805668bea8a7834fb8eee22e3") && /* InsertAtSlot */
           hash_ok(X4P(0xcc670), 468,
                   "dd29f1a7637f7948e8c774d39713a2482966e268cf370eab106036f5e6d771c5") && /* EnsureFreeSlots */
           hash_ok(X4P(0xced70), 184,
                   "3209f7be0616de6d0ecc20ce3cfd82fd16d0524c09635d86995210598b0a5f36"); /* Find */
}
static int rid_swap(uint64_t expected, uint64_t value) {
    DWORD old, ignored;
    if (!VirtualProtect(X4P(RID_REMOVE_ENTRY), 8, PAGE_EXECUTE_READWRITE, &old)) {
        return 0;
    }
    uint64_t actual = (uint64_t)InterlockedCompareExchange64((volatile LONG64 *)(X4P(RID_REMOVE_ENTRY)),
                                                             (LONG64)value, (LONG64)expected);
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    VirtualProtect(X4P(RID_REMOVE_ENTRY),8,old,&ignored);FlushInstructionCache(GetCurrentProcess(),X4P(RID_REMOVE_ENTRY),8);return actual==expected;
}
static int rid_install(void) {
    static const unsigned char native[8]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c};
    if(!thunk || !thunk_slot_ready(RID_REMOVE_THUNK)) {rid_stage="thunk";return 0;}
    // clang-format on
    if (!hash_ok(X4P(RID_REMOVE_ENTRY), 414,
                 "2ace935f514d696f4be0acbcb538baa81c82ebd95c2839d0f3906a73b340a921")) {
        rid_stage = "pins";
        return 0;
    }
    intptr_t distance = (intptr_t)(thunk + RID_REMOVE_THUNK + 32) - (intptr_t)(X4P(RID_REMOVE_ENTRY) + 5);
    if (distance < INT32_MIN || distance > INT32_MAX) {
        rid_stage = "distance";
        return 0;
    }
    memcpy(&rid_original_word, X4P(RID_REMOVE_ENTRY), 8);
    if (memcmp(&rid_original_word, native, 8)) {
        rid_stage = "entry";
        return 0;
    }
    rid_patched_word = rid_original_word;
    unsigned char *patch = (unsigned char *)&rid_patched_word;
    patch[0] = 0xe9;
    int32_t rel = (int32_t)distance;
    memcpy(patch + 1, &rel, 4);
    if (!rid_swap(rid_original_word, rid_patched_word)) {
        rid_stage = "swap";
        return 0;
    }
    rid_installed = 1;
    return 1;
}
#endif
/* ---- Arm ---- */

/* Right before LoadGame (UI thread, boot phase 0). base 0: observe. A rerun after a loading-UI reload is
 * accepted. */
static int rid_arm(uint32_t base) {
    if (rid_mode) {
        return stats.active && rid_base == base && rid_mode == (base ? RID_SET : RID_OBSERVE);
    }
    if (!stats.active || !boot_mode || boot_phase || stats.issued || GetCurrentThreadId() != ui_thread) {
        rid_stage = "phase";
        return 0;
    }
    if (!world_identity_installed || !world_identities) {
        rid_stage = "identities";
        return 0;
    }
    if (base > RID_BASE_MAX) {
        rid_stage = "base_range";
        return 0;
    }
    if (!rid_pins()) {
        rid_stage = "pins";
        return 0;
    }
    unsigned char *map = rid_map();
    if (!map) {
        rid_stage = "map";
        return 0;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(map + 0x10);
    if (base && !rid_install()) {
        return 0;
    }
    EnterCriticalSection(lock);
    rid_before = rid_counts(map);
    rid_head_before = rid_before.head;
    int ok = !base || rid_apply(map, base);
    if (ok) {
        rid_base = base;
        rid_now = rid_counts(map);
        rid_mode = base ? RID_SET : RID_OBSERVE;
        if (!base) {
            rid_stage = "observe";
        }
        InterlockedExchange(&rid_active, base ? 1 : 0);
    }
    LeaveCriticalSection(lock);
    if (!ok && rid_installed && rid_swap(rid_patched_word, rid_original_word)) {
        rid_installed = 0;
    }
    return ok;
}
