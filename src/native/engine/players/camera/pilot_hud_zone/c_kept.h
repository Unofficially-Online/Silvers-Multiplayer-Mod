/* HUD zone, part kept in C: X4's event handlers in its scanner vtables (pnat_swap8 of handlers the tests
 * compare by C name), with the RNG word held around X4's rescan. */

/* ---- X4's event handlers, ours in its vtables ---- */

/* An event for the scanners (section: changedhighwaysection, else changedzone): 1 when X4's rescan is not to run. */
static int phz_event_skip(int section) {
    unsigned char *player = phz_manager_player(), *zone = NULL;
    int highway = 0, fault = 0;
    if (phz_on && player && player == pslot_p1 && !InterlockedCompareExchange(&pres_open, 0, 0)) {
        /* client k outside its scope: the rescan would take slot 1's zone; the scope pass takes slot k's */
        InterlockedOr(&phz_deferred, section ? PHZ_DEFER_SECTION : PHZ_DEFER_ZONE);
        InterlockedIncrement64(&phz_ev_deferred);
        return 1;
    }
    if (!section || !player) {
        return 0;
    }
    __try {
        zone = phz_zone_of(player);
        highway = zone && phz_is(zone, PHZ_HIGHWAY_CLASS);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault || !zone || highway) {
        return 0; /* in a highway (or unknown): X4's rescan */
    }
    InterlockedIncrement64(&phz_ev_skipped);
    return 1;
}
static uint64_t *phz_hold(uint64_t *word) {
    uint64_t *rng = phz_rng_word ? phz_rng_word() : NULL;
    *word = rng ? *rng : 0;
    return rng;
}
static void phz_back(uint64_t *rng, uint64_t word) {
    if (rng && *rng != word) {
        *rng = word;
        InterlockedIncrement64(&phz_ev_rng);
    }
}
/* Slot 114: listener, sender, time, the new zone, the old one (U::ChangedZoneEvent's dispatch). */
static void phz_on_zone(void *listener, void *sender, double time, void *zone, void *old_zone) {
    InterlockedIncrement64(&phz_ev_zone);
    if (phz_event_skip(0)) {
        return;
    }
    uint64_t word = 0, *rng = phz_hold(&word);
    ((phz_zone_fn)phz_zone_original)(listener, sender, time, zone, old_zone);
    phz_back(rng, word);
}
/* Slot 118: listener, sender, time (U::ChangedHighwaySectionEvent's dispatch). */
static void phz_on_section(void *listener, void *sender, double time) {
    InterlockedIncrement64(&phz_ev_section);
    if (phz_event_skip(1)) {
        return;
    }
    uint64_t word = 0, *rng = phz_hold(&word);
    ((phz_section_fn)phz_section_original)(listener, sender, time);
    phz_back(rng, word);
}
/* Slots 114 and 118 of the four vtables to the handlers above, all or none (compare-and-swap against X4's). */
static int phz_events_install(void) {
    if (phz_events_installed) {
        return 1;
    }
    if (!phz_zone_original || !phz_section_original) {
        return 0;
    }
    unsigned done = 0;
    for (; done < PHZ_VTABLES; done++) {
        void **vtable = phz_event_vtables[done];
        if (!vtable || !pnat_swap8(&vtable[PHZ_ZONE_SLOT], phz_zone_original, (void *)phz_on_zone, 1)) {
            break;
        }
        if (!pnat_swap8(&vtable[PHZ_SECTION_SLOT], phz_section_original, (void *)phz_on_section, 1)) {
            pnat_swap8(&vtable[PHZ_ZONE_SLOT], (void *)phz_on_zone, phz_zone_original, 1);
            break;
        }
    }
    if (done == PHZ_VTABLES) {
        phz_events_installed = 1;
        return 1;
    }
    while (done--) {
        pnat_swap8(&phz_event_vtables[done][PHZ_ZONE_SLOT], (void *)phz_on_zone, phz_zone_original, 1);
        pnat_swap8(&phz_event_vtables[done][PHZ_SECTION_SLOT], (void *)phz_on_section, phz_section_original,
                   1);
    }
    return 0;
}
static void phz_events_uninstall(void) {
    if (!phz_events_installed) {
        return;
    }
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        pnat_swap8(&phz_event_vtables[i][PHZ_ZONE_SLOT], (void *)phz_on_zone, phz_zone_original, 1);
        pnat_swap8(&phz_event_vtables[i][PHZ_SECTION_SLOT], (void *)phz_on_section, phz_section_original, 1);
    }
    phz_events_installed = 0;
}
static int phz_events_intact(void) {
    if (!phz_events_installed) {
        return 1;
    }
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        if (*(void *volatile *)&phz_event_vtables[i][PHZ_ZONE_SLOT] != (void *)phz_on_zone ||
            *(void *volatile *)&phz_event_vtables[i][PHZ_SECTION_SLOT] != (void *)phz_on_section) {
            return 0;
        }
    }
    return 1;
}
