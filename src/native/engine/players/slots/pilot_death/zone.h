/* Pilot death, part: a flying slot's reference frame while X4's own player has no flight control. */

/* ---- The environment zone of a slot's controller ---- */

/* A docking PlayerController refreshes its frame offsets in 0xd9b250 from the environment zone, with no test
 * for none. X4 calls it outside every scope, where the zone is X4's own player's: none on foot. The entry is
 * hooked: for slot k's controller outside its scope the zone is slot k's own for the call; a zone of none
 * skips it. Pinned; else X4's own.
 * Status: zone=installed/own/none. */
#define PVEHK_ZONE 0xd9b250u
#define PVEHK_ZONE_SIZE 0x150u
#define PVEHK_ZONE_SHA "fd0f07686216a79b10edba28734546d7b2d301793798b5003884996c96965679"
#define PVEHK_ZONE_POINTER 0x6b661e8u /* players/slots/virtual_players.h: environment_zone */
#define PVEHK_ZONE_STUB 0x1c0u /* on the slots' near page, after the speech's (0x180, 0x1a0) */
#define PVEHK_ZONE_TRAMPOLINE 0x1e0u /* the routine's first instruction, then on at +5 */
static const unsigned char pvehk_zone_head[5] = {0x48, 0x89, 0x74, 0x24, 0x20};
typedef void (*pvehk_zone_fn)(void *controller);
static int pvehk_zone_installed;
static unsigned char pvehk_zone_patched[5];
static volatile LONG64 pvehk_zone_own, pvehk_zone_none;
static pvehk_zone_fn pvehk_zone_original; /* tests: in place of the trampoline */
/* Slot k's environment zone while its scope is closed, from its stored bank (pslot_exchange's order). */
static int pvehk_zone_stored(unsigned k, void **zone) {
    unsigned n = 0;
    for (unsigned i = 0; i < VPL_REGION_COUNT; i++) {
        const vpl_region *r = &vpl_regions[i];
        if (r->base != VPL_BASE_IMAGE || !(PSLOT_CLASSES >> r->cls & 1u)) {
            continue;
        }
        if (r->offset == PVEHK_ZONE_POINTER && r->size == 8 && n + 8u <= pslots[k].length) {
            memcpy(zone, pslots[k].store + n, 8);
            return 1;
        }
        n += r->size;
    }
    return 0;
}
__attribute__((noinline)) static void pvehk_zone(void *controller) {
    const pvehk_zone_fn original = pvehk_zone_original
                                           ? pvehk_zone_original
                                           : (pvehk_zone_fn)(void *)(pslot_page + PVEHK_ZONE_TRAMPOLINE);
    void *volatile *const live = (void *volatile *)(X4B(pnat_base, PVEHK_ZONE_POINTER));
    const unsigned k = pslot_of(controller);
    void *own = NULL;
    if (k && pstk_scope_slot != k && pslot_frame_thread() && pvehk_zone_stored(k, &own)) {
        if (!own) {
            InterlockedIncrement64(&pvehk_zone_none);
            return;
        }
        void *const was = *live;
        *live = own;
        original(controller);
        *live = was;
        InterlockedIncrement64(&pvehk_zone_own);
        return;
    }
    if (!*live) {
        InterlockedIncrement64(&pvehk_zone_none);
        return;
    }
    original(controller);
}
static void pvehk_zone_install(void) {
    DWORD old, ignored;
    int32_t rel = 0;
    if (pvehk_zone_installed || !pslot_page ||
        !hash_ok(X4B(pnat_base, PVEHK_ZONE), PVEHK_ZONE_SIZE, PVEHK_ZONE_SHA) ||
        memcmp(X4B(pnat_base, PVEHK_ZONE), pvehk_zone_head, sizeof(pvehk_zone_head))) {
        return;
    }
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return;
    }
    pview_abs_jump(pslot_page + PVEHK_ZONE_STUB, (void *)pvehk_zone);
    memcpy(pslot_page + PVEHK_ZONE_TRAMPOLINE, pvehk_zone_head, sizeof(pvehk_zone_head));
    pview_abs_jump(pslot_page + PVEHK_ZONE_TRAMPOLINE + sizeof(pvehk_zone_head),
                   X4B(pnat_base, PVEHK_ZONE) + sizeof(pvehk_zone_head));
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)(pslot_page + PVEHK_ZONE_STUB) - (intptr_t)(X4B(pnat_base, PVEHK_ZONE) + 5));
    pvehk_zone_patched[0] = 0xe9;
    memcpy(pvehk_zone_patched + 1, &rel, 4);
    if (pview_cas(PVEHK_ZONE, pvehk_zone_head, pvehk_zone_patched, 5)) {
        pvehk_zone_installed = 1;
    }
}
static void pvehk_zone_restore(void) {
    if (pvehk_zone_installed && pview_cas(PVEHK_ZONE, pvehk_zone_patched, pvehk_zone_head, 5)) {
        pvehk_zone_installed = 0;
    }
}
