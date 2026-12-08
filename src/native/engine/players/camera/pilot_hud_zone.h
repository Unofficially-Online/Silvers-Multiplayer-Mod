/* HUD zone: the HUD of a player 2..N marks and targets the objects around that player, not player 1.
 * X4's HUD scanners hold the zone of X4's player, player 1 on every PC, so player k had no target boxes.
 * Each UI frame in client k's own scope, a scanner holding another zone is rescanned to slot k's zone.
 * Turn on: native_gate_pilot_present_hud_zone (on by default; needs native_gate_pilot_present).
 * Limits: client 1 still rescans at each highway section event while player 1 is in a highway, as stock.
 * History: docs/native/history/pilot_hud_zone.md */

/* How it works.
 * The HUD's target elements are messages that X4's UI message manager makes from its sources. A scanner
 * holds ONE zone, found from the manager's player, with a message for every object in it and its neighbours.
 * In client k's scope X4's player stands in slot k's room, so X4's own rescan finds slot k's zone.
 * X4's rescans from zone and highway events run outside the scope: on clients 2..N they wait for the pass.
 * Every rescan holds the simulation's random word, and its runtime IDs are the UI's own. */

/* Entry points.
 *   phz_pins(), phz_events_install(), phz_events_uninstall(), phz_reset()
 *                                players/camera/lua/pilot_hud_zone_lua.h: gate.pilot_present_hud_zone, at arming
 *   phz_scope_pass()             players/slots/pilot_present.h pres_ui_move: every UI frame in this
 *                                client's scope, before X4's UI move
 *   phz_on_zone, phz_on_section  called by X4: slots 114 and 118 of the four scanner vtables, UI thread
 *   phz_status(out, size)        pilot_present: a fragment of the PILOT_INPUTS present row */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_present_hud_zone   on by default: the handlers on every client, the pass on 2..N
 *   Stop reason: none; a fault in X4's rescan ends the module on this client (faults=), not the session.
 *   Limits: no restore at the stop: the vtable slots stay ours after the session.
 *   Status: phz_status, a fragment of the present row; tools parse its keys. */

/* ---- X4's message manager and scanners ---- */

#define PHZ_MANAGER 0x38f4c38u /* the message manager as its sources read it */
#define PHZ_MANAGER_PLAYER 0x60u
#define PHZ_MAP_HEADER 0x20u /* the manager: its sources' map, the header node */
#define PHZ_MAP_FIRST 0x40u /* the manager: the first node (header +0x20) */
#define PHZ_NODE_PARENT 0x0u
#define PHZ_NODE_LEFT 0x8u
#define PHZ_NODE_RIGHT 0x10u
#define PHZ_NODE_BEGIN 0x28u /* a node: its sources, begin and end */
#define PHZ_NODE_END 0x30u
#define PHZ_SCAN_SLOT 570u /* a source's vtable +0x11d0: re-anchor and rescan */
#define PHZ_SCAN 0xad8dc0u /* UI::ICom::AdjacentZoneScanner's slot 570 */
#define PHZ_STARTED 0x18u /* a scanner: slot 569 ran (its flag) */
#define PHZ_ZONE 0x28u /* a scanner: the zone it holds */
#define PHZ_IS_CLASS 0x11e8u /* a component's vtable: IsOfClass(int) */
#define PHZ_ZONE_CLASS 0x6d
#define PHZ_PARENT 0x70u
#define PHZ_ID 0x8u /* a component: its runtime ID */
#define PHZ_DEPTH 24u
#define PHZ_NODES 512u
#define PHZ_SCANNERS 64u
/* the scanner's changedzone / changedhighwaysection handler: movaps xmm1, xmm2; jmp the rescan */
#define PHZ_EVENT 0xad92e0u
#define PHZ_ZONE_SLOT 114u /* a listener's changedzone (0x57) handler, vtable +0x390 */
#define PHZ_SECTION_SLOT 118u /* a listener's changedhighwaysection (0x4b) handler, vtable +0x3b0 */
/* U::ChangedHighwaySectionEvent's dispatch: jmp [listener's vtable +0x3b0] */
#define PHZ_SECTION_DISPATCH 0x5be230u
#define PHZ_HIGHWAY_CLASS 0x33 /* a highway (U::Highway and every kind of it) */
/* a forced rescan on slot k's highway: at most once per this many scope passes */
#define PHZ_SECTION_PASSES 30u
#define PHZ_DEFER_ZONE 1
#define PHZ_DEFER_SECTION 2
static const struct {
    unsigned rva, size;
    const char *sha;
} phz_pin_table[] = {
        {0xad8dc0u, 0x133u,
         "47b31ca32fab76d84f60e69c0a892ecf9e39d67c34e450534884f901dd338a4e"}, /* slot 570: the listeners, the rescan */
        {0xad8f30u, 0x3aeu,
         "5f63d879e13c6ec737818503f54bbc8bee9862463179a7b878f35dd4c937f4c0"}, /* the rescan: the player's zone, +0x28 */
        {0xad8f00u, 0x26u,
         "a26b6d913dff927c768d742f7e87f9ae5ba3bd2de03a655778725f9c314be787"}, /* slot 569: +0x18, then slot 570 */
        {0xaea500u, 0x151u,
         "9b71ed71191fdc44740aeda13c9378871b317e07fca72bdcccba4fd738a9557d"}, /* the player setter: the map, slot 570 */
        {PHZ_EVENT, 0x8u,
         "a527493190893b85428910e643e40b5843bcf449592fdc8a1b60187e93ad0d2d"}, /* slots 114/118: the rescan */
        {PHZ_SECTION_DISPATCH, 0x13u,
         "16675bd192515f24e18d1fbd435b6dd0f775b4457305df0358c9a29758e6316a"}}; /* the section event to slot 118 */
#define PHZ_PIN_COUNT (sizeof(phz_pin_table) / sizeof(*phz_pin_table))
/* AdjacentZoneScanner, BasicMessageSource, FastObjectSource, PlayerCapShipSource: slot 570 is the scanner's. */
static const uint32_t phz_vtables[] = {0x2beea08u, 0x2bec628u, 0x2be59a0u, 0x2be7d78u};
#define PHZ_VTABLES (sizeof(phz_vtables) / sizeof(*phz_vtables))

/* ---- State ---- */

/* Set at arming on the UI thread. */
static int phz_on, phz_asked; /* armed on a client of slot 2..N; asked (gate.pilot_present_hud_zone) */
static unsigned char **phz_manager_at; /* where the manager is read (image+PHZ_MANAGER, a test's) */
static const void *phz_scan; /* the scanner's slot 570 (image+PHZ_SCAN, a test's) */
/* The scope pass's results (UI thread; the counters are interlocked). */
static unsigned phz_last_scanners;
static uint64_t phz_last_from, phz_last_to;
static volatile LONG64 phz_passes, phz_rescans, phz_faults, phz_other, phz_nozone, phz_unreadable;
/* The event handlers (slots 114/118): the vtables they are swapped in, X4's handler of each, the RNG word they hold. */
static void **phz_event_vtables[PHZ_VTABLES];
static void *phz_zone_original, *phz_section_original;
static uint64_t *(*phz_rng_word)(void);
static int phz_events_installed;
static volatile LONG
        phz_deferred; /* PHZ_DEFER_*: events client k did not run outside its scope, for the next pass */
static LONG64 phz_forced_pass =
        -(LONG64)PHZ_SECTION_PASSES; /* the pass of the last forced rescan on slot k's highway */
static volatile LONG64 phz_ev_zone, phz_ev_section, phz_ev_deferred, phz_ev_skipped, phz_ev_forced,
        phz_ev_rng;

/* ---- Pins ---- */

static int phz_pins(void) {
    for (unsigned i = 0; i < PHZ_PIN_COUNT; i++) {
        if (!hash_ok(X4P(phz_pin_table[i].rva), phz_pin_table[i].size, phz_pin_table[i].sha)) {
            pin_failed_rva = phz_pin_table[i].rva;
            return 0;
        }
    }
    for (unsigned i = 0; i < PHZ_VTABLES; i++) {
        void *const *vtable = (void *const *)(X4P(phz_vtables[i]));
        if (vtable[PHZ_SCAN_SLOT] != (void *)(X4P(PHZ_SCAN))) {
            pin_failed_rva = phz_vtables[i];
            return 0;
        }
        if (!phz_events_installed && (vtable[PHZ_ZONE_SLOT] != (void *)(X4P(PHZ_EVENT)) ||
                                      vtable[PHZ_SECTION_SLOT] != (void *)(X4P(PHZ_EVENT)))) {
            pin_failed_rva = phz_vtables[i];
            return 0;
        }
    }
    phz_manager_at = (unsigned char **)(X4P(PHZ_MANAGER));
    phz_scan = X4P(PHZ_SCAN);
    if (!phz_events_installed) {
        for (unsigned i = 0; i < PHZ_VTABLES; i++) {
            phz_event_vtables[i] = (void **)(X4P(phz_vtables[i]));
        }
        phz_zone_original = phz_section_original = X4P(PHZ_EVENT);
        phz_rng_word = vps_tls_rng;
    }
    return 1;
}

/* ---- Reading the manager ---- */

typedef unsigned char (*phz_is_class_fn)(void *component, int klass);
typedef void (*phz_scan_fn)(void *source, void *old_player);
typedef void (*phz_zone_fn)(void *listener, void *sender, double time, void *zone, void *old_zone);
typedef void (*phz_section_fn)(void *listener, void *sender, double time);
/* X4's walk in the rescan: the first zone among p and its parents; NULL none or unreadable. */
static unsigned char *phz_zone_of(unsigned char *p) {
    for (unsigned depth = 0; p && depth < PHZ_DEPTH; depth++) {
        unsigned char *vtable = NULL;
        phz_is_class_fn is_a = NULL;
        if (!read_local(p, &vtable, 8) || !vtable || !read_local(vtable + PHZ_IS_CLASS, &is_a, 8) || !is_a) {
            return NULL;
        }
        if (is_a(p, PHZ_ZONE_CLASS)) {
            return p;
        }
        if (!read_local(p + PHZ_PARENT, &p, 8)) {
            return NULL;
        }
    }
    return NULL;
}
/* The next node of the map, as 0xaea500 walks it; NULL unreadable. */
static unsigned char *phz_next(unsigned char *node) {
    unsigned char *at = NULL, *up = NULL, *left = NULL;
    if (!read_local(node + PHZ_NODE_RIGHT, &at, 8)) {
        return NULL;
    }
    if (at) {
        for (unsigned depth = 0; depth < PHZ_DEPTH; depth++) {
            if (!read_local(at + PHZ_NODE_LEFT, &left, 8)) {
                return NULL;
            }
            if (!left) {
                return at;
            }
            at = left;
        }
        return NULL;
    }
    if (!read_local(node + PHZ_NODE_PARENT, &up, 8) || !up) {
        return NULL;
    }
    for (unsigned depth = 0; depth < PHZ_DEPTH; depth++) {
        if (!read_local(up + PHZ_NODE_LEFT, &left, 8)) {
            return NULL;
        }
        if (left == node) {
            return up;
        }
        node = up;
        if (!read_local(node + PHZ_NODE_PARENT, &up, 8) || !up) {
            return NULL;
        }
    }
    return NULL;
}
static uint64_t phz_id(const unsigned char *component) {
    uint64_t id = 0;
    if (component) {
        read_local(component + PHZ_ID, &id, 8);
    }
    return id;
}
/* A component of class `klass` (X4's IsOfClass); 0 unreadable. */
static int phz_is(unsigned char *component, int klass) {
    unsigned char *vtable = NULL;
    phz_is_class_fn is_a = NULL;
    return component && read_local(component, &vtable, 8) && vtable &&
           read_local(vtable + PHZ_IS_CLASS, &is_a, 8) && is_a && is_a(component, klass);
}
/* The manager's player, NULL none or unreadable. */
static unsigned char *phz_manager_player(void) {
    unsigned char *manager = NULL, *player = NULL;
    return phz_manager_at && read_local(phz_manager_at, &manager, 8) && manager &&
                           read_local(manager + PHZ_MANAGER_PLAYER, &player, 8)
                   ? player
                   : NULL;
}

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

/* ---- The scope pass ---- */

/* Every UI frame in this client's own presentation scope (pres_ui_move): rescan the scanners that hold
 * another zone. Only started scanners, only while the manager's player is X4's own. */
static void phz_scope_pass(void) {
    unsigned char *manager = NULL, *player = NULL, *zone = NULL, *node = NULL, *scanners[PHZ_SCANNERS],
                  *from[PHZ_SCANNERS];
    unsigned found = 0, count = 0;
    int highway = 0, force = 0;
    if (!phz_on || !phz_manager_at || !phz_scan || !InterlockedCompareExchange(&pres_open, 0, 0)) {
        return;
    }
    InterlockedIncrement64(&phz_passes);
    if (!read_local(phz_manager_at, &manager, 8) || !manager ||
        !read_local(manager + PHZ_MANAGER_PLAYER, &player, 8)) {
        InterlockedIncrement64(&phz_unreadable);
        return;
    }
    if (!player || player != pslot_p1) {
        InterlockedIncrement64(&phz_other);
        return;
    } /* not X4's own player: left as it is */
    int fault = 0;
    __try {
        zone = phz_zone_of(player);
        highway = zone && phz_is(zone, PHZ_HIGHWAY_CLASS);
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                 : EXCEPTION_CONTINUE_SEARCH) {
        fault = 1;
    }
    if (fault) {
        phz_on = 0;
        InterlockedIncrement64(&phz_faults);
        return;
    }
    if (!zone) {
        InterlockedIncrement64(&phz_nozone);
        return;
    }
    /* A section event X4 did not run: slot k's own highway may have moved on (X4 rescans its player's highway at each). */
    if (InterlockedAnd(&phz_deferred, ~(LONG)(PHZ_DEFER_ZONE | PHZ_DEFER_SECTION)) & PHZ_DEFER_SECTION &&
        highway) {
        if (phz_passes - phz_forced_pass >= (LONG64)PHZ_SECTION_PASSES) {
            force = 1;
        } else {
            InterlockedOr(&phz_deferred, PHZ_DEFER_SECTION); /* later, once the interval has passed */
        }
    }
    if (!read_local(manager + PHZ_MAP_FIRST, &node, 8)) {
        InterlockedIncrement64(&phz_unreadable);
        return;
    }
    for (unsigned n = 0; node && node != manager + PHZ_MAP_HEADER; n++) {
        unsigned char *begin = NULL, *end = NULL;
        if (n >= PHZ_NODES || !read_local(node + PHZ_NODE_BEGIN, &begin, 8) ||
            !read_local(node + PHZ_NODE_END, &end, 8) || end < begin || (size_t)(end - begin) > 8u * 4096u) {
            InterlockedIncrement64(&phz_unreadable);
            return;
        }
        for (unsigned char *at = begin; at < end; at += 8) {
            unsigned char *source = NULL, *vtable = NULL, *held = NULL, started = 0;
            const void *scan = NULL;
            if (!read_local(at, &source, 8) || !source || !read_local(source, &vtable, 8) || !vtable ||
                !read_local(vtable + 8u * PHZ_SCAN_SLOT, &scan, 8) || scan != phz_scan) {
                continue;
            }
            found++;
            if (!read_local(source + PHZ_STARTED, &started, 1) || !started ||
                !read_local(source + PHZ_ZONE, &held, 8) || (held == zone && !force)) {
                continue;
            }
            if (count < PHZ_SCANNERS) {
                scanners[count] = source;
                from[count] = held;
                count++;
            }
        }
        node = phz_next(node);
    }
    phz_last_scanners = found;
    if (force) {
        phz_forced_pass = phz_passes;
        InterlockedIncrement64(&phz_ev_forced);
    }
    for (unsigned i = 0; i < count; i++) {
        uint64_t word = 0, *rng = pres_rng_hold(&word);
        __try {
            ((phz_scan_fn)phz_scan)(scanners[i], player);
        } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER
                                                                     : EXCEPTION_CONTINUE_SEARCH) {
            fault = 1;
        }
        pres_rng_back(rng, word);
        if (fault) {
            phz_on = 0;
            InterlockedIncrement64(&phz_faults);
            return;
        }
        InterlockedIncrement64(&phz_rescans);
        phz_last_from = phz_id(from[i]);
        phz_last_to = phz_id(zone);
    }
}

/* ---- Reset and status ---- */

static void phz_reset(void) {
    phz_passes = phz_rescans = phz_faults = phz_other = phz_nozone = phz_unreadable = 0;
    phz_last_scanners = 0;
    phz_last_from = phz_last_to = 0;
    phz_ev_zone = phz_ev_section = phz_ev_deferred = phz_ev_skipped = phz_ev_forced = phz_ev_rng = 0;
    phz_deferred = 0;
    phz_forced_pass = -(LONG64)PHZ_SECTION_PASSES;
}
static int phz_status(char *out, size_t capacity) {
    status_row row = status_continue(out, capacity);
    status_key(&row, "hud_zone");
    status_append_int(&row, phz_on);
    status_append_text(&row, "/");
    status_append_i64(&row, phz_passes);
    status_append_text(&row, "/");
    status_append_i64(&row, phz_rescans);
    status_append_text(&row, "/");
    status_append_uint(&row, phz_last_scanners);
    status_append_text(&row, "/");
    status_append_i64(&row, phz_faults);
    status_append_text(&row, "/");
    status_append_i64(&row, phz_other);
    status_append_text(&row, "/");
    status_append_i64(&row, phz_nozone);
    if (phz_unreadable) {
        status_append_text(&row, "/u");
        status_append_i64(&row, phz_unreadable);
    }
    if (phz_rescans) {
        status_append_text(&row, "/");
        status_append_hex_u64(&row, phz_last_from);
        status_append_text(&row, ">");
        status_append_hex_u64(&row, phz_last_to);
    }
    if (status_fits(&row)) {
        status_key(&row, "hud_events");
        status_append_int(&row, phz_events_installed);
        status_append_text(&row, phz_events_intact() ? "" : "x");
        status_append_text(&row, "/");
        status_append_i64(&row, phz_ev_zone);
        status_append_text(&row, "/");
        status_append_i64(&row, phz_ev_section);
        status_append_text(&row, "/");
        status_append_i64(&row, phz_ev_deferred);
        status_append_text(&row, "/");
        status_append_i64(&row, phz_ev_skipped);
        status_append_text(&row, "/");
        status_append_i64(&row, phz_ev_forced);
        status_append_text(&row, "/");
        status_append_i64(&row, phz_ev_rng);
    }
    return status_end(&row);
}
