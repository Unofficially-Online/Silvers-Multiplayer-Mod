/* Pilot slots, part: the runtime ID ranges the steps that build P_k allocated, for a joiner to replay. */

/* ---- Join ranges ---- */

/* The shared runtime ID head around each step that builds P_k. With native_gate_runtime_ids in set mode the
 * head is a plain counter on the allocating thread, so [before, after) is the same on every client; a joiner
 * replays the ranges (players/slots/pilot_join.h). 0 when runtime IDs are not in set mode. */
static uint32_t pjoin_head(void) {
    unsigned char *map = rid_mode == RID_SET ? rid_map() : NULL;
    if (!map) {
        return 0;
    }
    CRITICAL_SECTION *lock = (CRITICAL_SECTION *)(map + 0x10);
    EnterCriticalSection(lock);
    const uint32_t head = *(volatile uint32_t *)(map + RID_F_HEAD);
    LeaveCriticalSection(lock);
    return head;
}
static void pjoin_mark(unsigned k, unsigned step, int after) {
    if (k >= 2 && k <= PILOT_SLOTS && step < PJOIN_STEPS) {
        pjoin_range[k][step][after ? 1 : 0] = pjoin_head();
    }
}
