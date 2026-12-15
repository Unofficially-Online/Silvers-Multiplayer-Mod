/* Join IDs, kept C part: arm and restore (the shared list's blocks, the load list, the pins and the three
 * patched call sites through join_precise). Included by session/join/join_ids.h at this spot, and by
 * join_ids/rust.h. */

/* ---- Arm and restore ---- */

/* Under the critical section, before the load: the shared list's blocks up to the session's next slot
 * (EnsureFreeSlots with the free count below its threshold, one block a call), then the load list in its own
 * block (zeroed, RID_BLOCK_BYTES). */
static int join_ids_prepare(unsigned char *map, uint32_t want, void *block) {
    if (*(void *volatile *)(map + RID_F_BLOCKS + RID_JOIN_BLOCK * 8u)) {
        return join_ids_fail("block");
    }
    while (*(volatile uint32_t *)(map + RID_F_TAIL) < want) {
        const uint32_t free = *(volatile uint32_t *)(map + RID_F_FREE),
                       tail = *(volatile uint32_t *)(map + RID_F_TAIL);
        *(volatile uint32_t *)(map + RID_F_FREE) = 0;
        const int appended = join_ids_ensure_native
                                     ? join_ids_ensure_native(map) != 0
                                     : ((join_ids_ensure_fn)(void *)(X4P(JOIN_IDS_ENSURE)))(map) != 0;
        const int ok = appended && *(volatile uint32_t *)(map + RID_F_TAIL) == tail + 0x100000u &&
                       *(volatile uint32_t *)(map + RID_F_FREE) == 0x100000u;
        *(volatile uint32_t *)(map + RID_F_FREE) = free + (ok ? 0x100000u : 0u);
        if (!ok) {
            return join_ids_fail("append");
        }
        InterlockedIncrement64(&join_ids_appended);
    }
    rid_local_link(map, &join_ids_list, RID_JOIN_BLOCK, block);
    join_ids_built = 1;
    return 1;
}
#ifndef JOIN_OWN_PLATFORM
static const uint32_t join_ids_sites[3] = {JOIN_IDS_NODE_SITE, JOIN_IDS_CONN_SITE, JOIN_IDS_MADE_SITE};
static const uint32_t join_ids_entries[3] = {JOIN_IDS_NODE_ENTRY, JOIN_IDS_ATTRIBUTE, JOIN_IDS_MADE_ENTRY};
static const unsigned join_ids_thunks[3] = {JOIN_IDS_NODE_THUNK, JOIN_IDS_CONN_THUNK, JOIN_IDS_MADE_THUNK};
static int32_t join_ids_original[3], join_ids_patched[3];
static unsigned char join_ids_taken[3];
static int join_ids_call_is(uint32_t site, uint32_t target) {
    int32_t rel;
    return X4P(site)[0] == 0xe8 && (memcpy(&rel, X4P(site) + 1, 4), X4REL(site + 5u, rel) == target);
}
static int join_ids_pins(void) {
    return hash_ok(X4P(0x8e31fd), 51,
                   "64be49ff23405847ee437020a54898b8819c6ad6f4246b969fa9564dda859fc3") && /* the class switch's head */
           hash_ok(X4P(0x8e566a), 32,
                   "0b261b64082f66243f6de359e3109cba4dd2a25a75e15a9995ce35a591a74649") && /* the component's ID import */
           hash_ok(X4P(0x8e5728), 104,
                   "568e08e78ddb78a51d081aa50958affe8ed2a1d4c735e0897004871542adaaab") && /* the connection's */
           hash_ok(X4P(JOIN_IDS_NODE_ENTRY), 64,
                   "6998bde5b7bc54ff63a794b7be9a27614ef582b767169c5324769d15f2459e80") &&
           hash_ok(X4P(JOIN_IDS_ATTRIBUTE), 64,
                   "8465f9fb097ed4733d06851e4d26d3075c3611a352d9277840c87db4d9dececd") &&
           join_ids_call_is(JOIN_IDS_COMPONENT_A - 5u, 0xcc220u) &&
           join_ids_call_is(JOIN_IDS_COMPONENT_B - 5u, 0xcc220u) &&
           join_ids_call_is(JOIN_IDS_CONNECTION - 5u, 0xcc220u);
}
static void join_ids_restore(void) {
    InterlockedExchange(&join_ids_active, 0);
    for (unsigned i = 0; i < 3; i++) {
        if (join_ids_taken[i] &&
            join_precise_rel(join_ids_sites[i], join_ids_patched[i], join_ids_original[i], 0)) {
            join_ids_taken[i] = 0;
        }
    }
}

static int join_ids_check_pins(void) {
    for (unsigned i = 0; i < 3; i++) {
        if (!thunk || !thunk_slot_ready(join_ids_thunks[i])) {
            return join_ids_fail("thunk");
        }
    }
    if (!join_ids_built && !join_ids_pins()) {
        return join_ids_fail("pins");
    }
    if (join_cue_ids_on && !join_cue_ids_pins()) {
        return join_ids_fail("cue_pins");
    }
    return 1;
}

/* join_load (UI thread, before LoadGame, after a set rid_arm): the session's next slot from the package.
 * 1 armed or off. */
static int join_ids_arm(uint64_t next) {
    if (!join_ids_on || InterlockedCompareExchange(&join_ids_active, 0, 0)) {
        return 1;
    }
    const uint32_t last = join_ids_recycle_blocks * RID_BLOCK_LAST;
    const uint32_t want = join_ids_recycle_blocks ? last + 1u : (uint32_t)next & 0x1ffffffu;
    if (rid_mode != RID_SET || !InterlockedCompareExchange(&rid_active, 0, 0) || rid_sealed) {
        return join_ids_fail("rid");
    }
    if (join_ids_recycle_blocks
                ? join_ids_recycle_blocks >= RID_JOIN_BLOCK
                : (next >> 25 || want <= rid_base || ((want - 1u) >> 20) >= RID_JOIN_BLOCK - 1u)) {
        return join_ids_fail("next");
    }
    if (!created_installed || !world_identity_installed) {
        return join_ids_fail("hooks");
    }
    if (!join_ids_check_pins()) {
        return 0;
    }
    unsigned char *map = rid_map();
    if (!map) {
        return join_ids_fail("map");
    }
    if (!join_ids_built) {
        if (*(void *volatile *)(map + RID_F_BLOCKS + RID_JOIN_BLOCK * 8u)) {
            return join_ids_fail("block");
        }
        void *block = rid_allocate(RID_BLOCK_BYTES);
        if (!block) {
            return join_ids_fail("allocate");
        }
        memset(block, 0, RID_BLOCK_BYTES);
        CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(map + 0x10);
        EnterCriticalSection(lock);
        const int ok = join_ids_prepare(map, join_ids_recycle_blocks ? last : want, block);
        LeaveCriticalSection(lock);
        if (!ok) {
            return 0;
        }
    }
    for (unsigned i = 0; i < 3; i++) {
        if (!join_precise_take(&join_ids_sites[i], 1, join_ids_entries[i], join_ids_thunks[i],
                               &join_ids_original[i], &join_ids_patched[i], &join_ids_taken[i], 0)) {
            join_ids_restore();
            return join_ids_fail("site");
        }
    }
    join_ids_want = want;
    join_ids_stage = "armed";
    InterlockedExchange(&join_ids_active, 1);
    return 1;
}
#else
static int join_ids_arm(uint64_t next) {
    (void)next;
    return !join_ids_on;
}   /* the Linux gate: its own sites (not yet) */
static void join_ids_restore(void) {
}
#endif
