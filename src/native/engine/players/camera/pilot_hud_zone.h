/* HUD zone: the HUD of a player 2..N marks and targets the objects around that player, not player 1.
 * X4's HUD scanners hold the zone of X4's player, player 1 on every PC, so player k had no target boxes.
 * Each UI frame in client k's own scope, a scanner holding another zone is rescanned to slot k's zone.
 * Turn on: native_gate_pilot_present_hud_zone (on by default; needs native_gate_pilot_present).
 * Limits: client 1 still rescans at each highway section event while player 1 is in a highway, as stock.
 * History: docs/native/history/pilot_hud_zone.md */

#ifndef X4MP_RUST_PILOT_HUD_ZONE /* the C module; Rust: src/native/rust/engine */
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
#include "players/camera/pilot_hud_zone/types.h"

/* ---- State ---- */

/* Set at arming on the UI thread. */
static int phz_on, phz_asked; /* armed on a client of slot 2..N; asked (gate.pilot_present_hud_zone) */
static const void *phz_scan; /* the scanner's slot 570 (image+PHZ_SCAN, a test's) */
/* The scope pass's results (UI thread; the counters are interlocked). */
static unsigned phz_last_scanners;
static uint64_t phz_last_from, phz_last_to;
static volatile LONG64 phz_passes, phz_rescans, phz_faults, phz_other, phz_nozone, phz_unreadable;
#include "players/camera/pilot_hud_zone/c_shared.h"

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

#include "players/camera/pilot_hud_zone/c_kept.h"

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
#else
#include "players/camera/pilot_hud_zone/rust.h"
#endif
