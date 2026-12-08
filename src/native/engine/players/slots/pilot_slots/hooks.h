/* Pilot slots, part: the near page, X4's call sites in and out, and the take-1 seat pass that installs
 * them. */

/* ---- The near page ---- */
static unsigned char *pslot_alloc_page(void) {
    uintptr_t at = (uintptr_t)(X4B(pnat_base, PSLOT_CALL_SITE)) & ~(uintptr_t)65535;
    for (uintptr_t distance = 65536; distance < 0x70000000; distance += 65536) {
        for (int sign = -1; sign <= 1; sign += 2) {
            unsigned char *p = VirtualAlloc((void *)(sign < 0 ? at - distance : at + distance), PVIEW_PAGE,
                                            MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!p) {
                continue;
            }
            intptr_t d = (intptr_t)p - (intptr_t)(X4B(pnat_base, PSLOT_CALL_SITE) + 5);
            if (d > INT32_MIN + 0x10000 && d < INT32_MAX - 0x10000) {
                return p;
            }
            VirtualFree(p, 0, MEM_RELEASE);
        }
    }
    return NULL;
}

/* ---- Call sites ---- */

/* pilot_room_attention (native_gate_pilot_slots_room_attention): its hooks go in and out with the slots'
 * hooks, its pass runs in the live pass. */
static void prat_install(void);
static int prat_restore(void);
static int prat_intact(void);
static void prat_reset(void);
static void prat_pass(void);
static void amw_pass(uint64_t tick); /* players/missions/mission_waypoint.h */
static void ofd_pass(uint64_t tick); /* players/missions/offer_discovery.h */
static void eev_pass(uint64_t tick, uint64_t take); /* determinism/scripts/engine_event.h */
static int prat_status(char *out, size_t capacity, int n);
static int pslot_hook_install(void) {
    if (pslot_hook_installed) {
        return 1;
    }
    int32_t rel = (int32_t)((intptr_t)(X4B(pnat_base, PSLOT_UPDATE_RVA)) -
                            (intptr_t)(X4B(pnat_base, PSLOT_CALL_SITE) + 5));
    pslot_site_original[0] = 0xe8;
    memcpy(pslot_site_original + 1, &rel, 4);
    if (memcmp(X4B(pnat_base, PSLOT_CALL_SITE), pslot_site_original, 5)) {
        return 0;
    }
    if (!pslot_page && !(pslot_page = pslot_alloc_page())) {
        return 0;
    }
    DWORD old, ignored;
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_READWRITE, &old)) {
        return 0;
    }
    memset(pslot_page, 0xcc, 64);
    pview_abs_jump(pslot_page, (void *)pslot_update);
    if (!VirtualProtect(pslot_page, PVIEW_PAGE, PAGE_EXECUTE_READ, &ignored)) {
        return 0;
    }
    FlushInstructionCache(GetCurrentProcess(), pslot_page, PVIEW_PAGE);
    rel = (int32_t)((intptr_t)pslot_page - (intptr_t)(X4B(pnat_base, PSLOT_CALL_SITE) + 5));
    pslot_site_patched[0] = 0xe8;
    memcpy(pslot_site_patched + 1, &rel, 4);
    if (!pview_cas(PSLOT_CALL_SITE, pslot_site_original, pslot_site_patched, 5)) {
        return 0;
    }
    pslot_hook_installed = 1;
    /* The lookup before it (update.h): where its site is this image's; else the pass's fallback as before. */
    pslot_lookup_installed = pnat_fn.controller == (void *(*)(void *))(X4B(pnat_base, PSLOT_LOOKUP_RVA)) &&
                             pres_site_install(PSLOT_LOOKUP_SITE, PSLOT_LOOKUP_RVA, PSLOT_LOOKUP_STUB,
                                               (void *)pslot_lookup, pslot_lookup_patched);
    /* The bank reset's read of this client's input object (update.h): this image only (the lookup tells). */
    pslot_flag_installed =
            pslot_lookup_installed && pview_cas(PSLOT_FLAG_SITE, pslot_flag_original, pslot_flag_patched, 2);
    /* The HUD's flight control events (hud_events.h): this image only, pinned. */
    if (pslot_lookup_installed) {
        (void)phud_install();
    }
    /* A slot's docking ship (controller_end.h): this image only, pinned. */
    if (pslot_lookup_installed) {
        pslot_ctl_end_install();
    }
    /* A slot's player's room at inroom (players/slots/pilot_room_attention.h): with its option, pinned. */
    prat_install();
    return 1;
}
static int pslot_hook_uninstall(void) {
    if (!pslot_hook_installed) {
        return 1;
    }
    if (!prat_restore()) {
        return 0;
    }
    if (!pslot_ctl_end_restore()) {
        return 0;
    }
    if (!phud_uninstall()) {
        return 0;
    }
    if (pslot_flag_installed) {
        if (!pview_cas(PSLOT_FLAG_SITE, pslot_flag_patched, pslot_flag_original, 2)) {
            return 0;
        }
        pslot_flag_installed = 0;
    }
    if (pslot_lookup_installed) {
        if (!pres_site_uninstall(PSLOT_LOOKUP_SITE, PSLOT_LOOKUP_RVA, pslot_lookup_patched)) {
            return 0;
        }
        pslot_lookup_installed = 0;
    }
    if (!pview_cas(PSLOT_CALL_SITE, pslot_site_patched, pslot_site_original, 5)) {
        return 0;
    }
    pslot_hook_installed = 0;
    return 1;
}
static int pslot_hook_intact(void) {
    unsigned char jump[14];
    if (!pslot_hook_installed || !pslot_page ||
        memcmp(X4B(pnat_base, PSLOT_CALL_SITE), pslot_site_patched, 5)) {
        return 0;
    }
    if (pslot_lookup_installed && memcmp(X4B(pnat_base, PSLOT_LOOKUP_SITE), pslot_lookup_patched, 5)) {
        return 0;
    }
    if (pslot_flag_installed && memcmp(X4B(pnat_base, PSLOT_FLAG_SITE), pslot_flag_patched, 2)) {
        return 0;
    }
    if (pslot_ctl_end_installed && memcmp(X4B(pnat_base, PSLOT_CTL_END), pslot_ctl_end_patched, 5)) {
        return 0;
    }
    if (!prat_intact()) {
        return 0;
    }
    if (phud_installed && (*(void *volatile *)(X4B(pnat_base, PHUD_STARTED_EVENT) + PHUD_DISPATCH_SLOT) !=
                                   (void *)phud_started ||
                           *(void *volatile *)(X4B(pnat_base, PHUD_STOPPED_EVENT) + PHUD_DISPATCH_SLOT) !=
                                   (void *)phud_stopped)) {
        return 0;
    }
    pview_abs_jump(jump, (void *)pslot_update);
    return !memcmp(pslot_page, jump, 14);
}

/* ---- The take-1 seat pass ---- */

static int pslot_seat_all(uint64_t take) {
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if ((pslot_mask >> (k - 1) & 1u) && pilot_slot_enrolled(k, take) && !pslot_seat(k)) {
            return 0;
        }
    }
    /* an absent slot's first store now, as the present ones' */
    for (unsigned k = 2; pslot_first_stores && k <= PILOT_SLOTS; k++) {
        pslot_slot *s = &pslots[k];
        if (!(pslot_mask >> (k - 1) & 1u) || pilot_slot_enrolled(k, take) || s->first_length) {
            continue;
        }
        if (!(s->first_length = pslot_store_init(s->first))) {
            return pslot_fail("first_store");
        }
        ++pslot_first_absent;
    }
    if (!pslot_hook_install()) {
        return pslot_fail("hook_install");
    }
    pslot_stage = "seated";
    return 1;
}
