/* Crowd watch, part: the update's own corridor move. dtCrowd::update calls movePosition once per agent;
 * its entry jumps to a stub on the watch's page, and the trampoline there runs X4's first instructions and
 * the rest. For the watched agent the stub notes the npos handed over, the corridor's place before and
 * after, and the answer. Nothing is changed: the call is X4's, with X4's arguments. */

/* The stub's target: X4's call through the trampoline, noted for the watched agent only. */
static uint64_t cwatch_move_call(void *corridor, float *npos, void *query, void *filter) {
    /* the trampoline: X4's first 11 bytes, then X4's rest */
    cwatch_mp_fn original = (cwatch_mp_fn)(void *)(cwatch_page + 0x20);
    unsigned char *mine = cwatch_agent_at;
    InterlockedIncrement64(&cwatch_mp_calls);
    if (!mine || (unsigned char *)corridor != mine + CWATCH_AGENT_AT) {
        return original(corridor, npos, query, filter);
    }
    float in[3], before[3], after[3];
    memcpy(in, npos, 12);
    memcpy(before, corridor, 12);
    const uint64_t answer = original(corridor, npos, query, filter);
    memcpy(after, corridor, 12);
    memcpy(cwatch_mp_in, in, 12);
    memcpy(cwatch_mp_before, before, 12);
    memcpy(cwatch_mp_after, after, 12);
    cwatch_mp_answer = answer;
    cwatch_mp_tick = stats.issued;
    InterlockedIncrement64(&cwatch_mp_mine);
    if (!(answer & 0xff)) {
        InterlockedIncrement64(&cwatch_mp_fail);
    } else if (!memcmp(before, after, 12)) {
        InterlockedIncrement64(&cwatch_mp_stuck);
    }
    return answer;
}
/* movePosition's first instructions: copied to the trampoline, then the entry jumps to the stub. */
static const unsigned char cwatch_entry[11] = {0x40, 0x53, 0x41, 0x57, 0x48, 0x81,
                                               0xec, 0x18, 0x01, 0x00, 0x00};
/* Patches the entry once both functions are pinned; site_why says which check failed. 1 when in. */
static int cwatch_site_install(void) {
    if (cwatch_site_in) {
        return 1;
    }
    if (x4_build) {
        cwatch_site_why = 1;
        return 0;
    }
    if (!image || !pnat_base) {
        cwatch_site_why = 2;
        return 0;
    }
    if (!hash_ok(X4P(CWATCH_UPDATE), 0x18de, CWATCH_UPDATE_SHA)) {
        cwatch_site_why = 3;
        return 0;
    }
    if (!hash_ok(X4P(CWATCH_MOVE_POS), 0x38c, CWATCH_MOVE_POS_SHA)) {
        cwatch_site_why = 4;
        return 0;
    }
    if (memcmp(X4P(CWATCH_MOVE_POS), cwatch_entry, 11)) {
        cwatch_site_why = 6;
        return 0;
    }
    if (!cwatch_page && !(cwatch_page = pslot_alloc_page())) {
        cwatch_site_why = 5;
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(cwatch_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        cwatch_site_why = 5;
        return 0;
    }
    pview_abs_jump(cwatch_page, (const void *)cwatch_move_call);
    memcpy(cwatch_page + 0x20, cwatch_entry, 11);
    pview_abs_jump(cwatch_page + 0x20 + 11, (const void *)X4P(CWATCH_MOVE_POS + 11));
    if (!VirtualProtect(cwatch_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        cwatch_site_why = 5;
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), cwatch_page, PVIEW_PAGE);
    const int32_t rel = (int32_t)((intptr_t)cwatch_page - (intptr_t)(X4P(CWATCH_MOVE_POS) + 5));
    cwatch_site_patched[0] = 0xe9;
    memcpy(cwatch_site_patched + 1, &rel, 4);
    if (!pview_cas(CWATCH_MOVE_POS, cwatch_entry, cwatch_site_patched, 5)) {
        cwatch_site_why = 7;
        return 0;
    }
    cwatch_site_in = 1;
    cwatch_site_why = 0;
    return 1;
}
/* X4's entry back. Only cwatch_arm(0) calls it. */
static void cwatch_site_uninstall(void) {
    if (cwatch_site_in && pview_cas(CWATCH_MOVE_POS, cwatch_site_patched, cwatch_entry, 5)) {
        cwatch_site_in = 0;
    }
}
