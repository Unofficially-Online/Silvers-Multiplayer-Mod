/* Price owner: a price modifier (a discount, a commission) given to player k counts for player k's own
 * company (factions mode). X4 files a player's modifiers on a station under its one player faction,
 * whichever player was given them, so player 2's reward discount went to player 1's company; and client k's
 * trade menu showed player 1's discounts and prices (S2 and S3, presentation only: client k now reads slot
 * k's player's list and the price for slot k's ship).
 * Turn on: native_gate_price_owner (on by default; needs native_gate_company_accounts).
 * Limits: Windows gate only. Coop changes nothing: every slot's faction is X4's player faction.
 * History: docs/native/history/price_owner.md */

/* How it works.
 * X4 updates and removes a player's modifiers in three functions; each names X4's player faction as the
 * faction the station keeps them for (nine loads in all, x4/price_owner/sites.h). Each load is rewritten to
 * call a stub of ours that asks pown_filing with the player the function works for (the register X4 keeps it
 * in, pinned): slot k's player (k >= 2) answers slot k's own faction, any other player X4's player faction.
 * The answer depends on the player and its slot's faction alone, so it is the same on every PC
 * (SIMULATION-AFFECTING). The UI's discount lookup (only the UI asks it) is handed X4's player, player 1's
 * object, on every client: its entry jumps to a stub that asks pown_lookup, which inside client k's
 * presentation scope (k >= 2, on the UI thread) answers slot k's player instead (PRESENTATION ONLY).
 * The trade's unit price keys the station's discount by its buyer's owner: the simulation's trade passes the
 * buying ship, the trade menu's data X4's player on every client; its two loads of that player call a stub
 * that asks pown_buyer, which inside client k's presentation scope answers slot k's ship (PRESENTATION
 * ONLY), so client k is shown the price its own trade pays. */

/* Entry points (Lua methods in players/factions/lua/price_owner_lua.h; other callers named).
 *   pown_arm()                    gate.price_owner(1): the probe, before the first tick
 *   pown_restore()                players/input/pilot_native.h: the restore at the session's end
 *   pown_status(out, capacity)    gate.price_owner_status(): the PRICE_OWNER row
 *   pown_filing(player)           called by X4: the nine loads, through the stubs
 *   pown_lookup(player)           called by X4: the discount lookup's entry, through its stub
 *   pown_buyer(player)            called by X4: the trade menu's two unit prices, through their stubs */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_price_owner    on by default; needs native_gate_company_accounts
 *   Stop reason: none of its own; the probe asserts on a refused arming, which stops the session.
 *   Status: pown_status, one row: filed = answers that named a slot's own faction (by slot 2..8 in
 *   filed_by), same = X4's answer kept, unowned = a slot's player without a faction to name; looked =
 *   client k's lookups that read slot k's player (by slot in looked_by); priced = client k's menu prices
 *   asked for slot k's ship (by slot in priced_by); why = what refused arming or restore. */

#include "x4/price_owner/sites.h"

/* ---- State ---- */

/* The module's state: arming and install on the UI thread, the answers' counters on any simulation thread. */
typedef struct pown_state {
    int armed;                                         /* gate.price_owner(1) succeeded */
    int installed;                                     /* our calls are at the sites and the lookup's entry */
    const char *why;                                   /* what refused arming or restore */
    unsigned char *page;                               /* our stubs, within a rel32 of the sites */
    unsigned char patched[POWN_SITES][POWN_SITE_SIZE]; /* the call written at each site */
    int prices_in;                                     /* our calls are at the menu's unit-price sites */
    volatile LONG64 asked;                             /* answers given (interlocked) */
    volatile LONG64 same;                              /* answers that kept X4's player faction */
    volatile LONG64 unowned;                           /* a slot's player whose slot had no faction */
    volatile LONG64 filed[PILOT_SLOTS + 1];            /* answers that named slot k's own faction, by k */
    volatile LONG64 looked[PILOT_SLOTS + 1];           /* client k's lookups of slot k's player, by k */
    volatile LONG64 priced[PILOT_SLOTS + 1];           /* client k's menu prices for slot k's ship, by k */
    unsigned char *(*now_test)(void);                  /* tests: X4's player faction as it stands */
    unsigned char *(*player_test)(unsigned k);         /* tests: slot k's player */
    unsigned char *(*faction_test)(unsigned k);        /* tests: slot k's faction */
    unsigned (*scope_test)(void);                      /* tests: the presentation scope's slot (0: none) */
    unsigned char *(*one_test)(void);                  /* tests: X4's player, player 1's object */
    unsigned char *(*canonical_test)(void);            /* tests: X4's player faction in the simulation */
    unsigned char *(*ship_test)(unsigned k);           /* tests: slot k's ship */
} pown_state;
/* The one state, made on first use. */
static pown_state *pown_current(void) {
    static pown_state state = {.why = "-"};
    return &state;
}

/* ---- The answer (S1) ---- */

/* Slot k's player object (k >= 2), else NULL. */
static unsigned char *pown_player(unsigned k) {
    pown_state *s = pown_current();
    if (s->player_test) {
        return s->player_test(k);
    }
    return k >= 2 && k <= PILOT_SLOTS ? pslots[k].player : NULL;
}
/* Slot k's faction: its ship's owner (x4lan_player<k> in factions mode, X4's player faction in coop). */
static unsigned char *pown_slot_faction(unsigned k) {
    pown_state *s = pown_current();
    if (s->faction_test) {
        return s->faction_test(k);
    }
    return uitrade_slot_faction(k);
}
/* The faction X4 files player's modifiers for: slot k's own faction for slot k's player, X4's player
 * faction for any other (player 1's). Called by X4 through the stubs, on any simulation thread. */
static __attribute__((noinline)) unsigned char *pown_filing(unsigned char *player) {
    pown_state *s = pown_current();
    unsigned char *now = s->now_test ? s->now_test() : pown_x4_faction_now();
    InterlockedIncrement64(&s->asked);
    for (unsigned k = 2; player && k <= PILOT_SLOTS; k++) {
        if (pown_player(k) != player) {
            continue;
        }
        unsigned char *own = pown_slot_faction(k);
        if (!own) {
            InterlockedIncrement64(&s->unowned);
            return now;
        }
        if (own == now) {
            break;
        }
        InterlockedIncrement64(&s->filed[k]);
        return own;
    }
    InterlockedIncrement64(&s->same);
    return now;
}

/* ---- The lookup (S2, presentation only) ---- */

/* The slot whose presentation scope is open on this client's UI thread (k >= 2), else 0. */
static unsigned pown_scope_slot(void) {
    pown_state *s = pown_current();
    if (s->scope_test) {
        return s->scope_test();
    }
    if (GetCurrentThreadId() != ui_thread || !pres_active || pres_slot < 2 || pres_slot > PILOT_SLOTS) {
        return 0;
    }
    return pres_slot;
}
/* X4's player faction as the simulation knows it: in client k's presentation X4's cell holds slot k's
 * faction (players/factions/faction_present.h), the simulation's is kept aside. */
static unsigned char *pown_canonical(void) {
    pown_state *s = pown_current();
    if (s->canonical_test) {
        return s->canonical_test();
    }
    if (fpres_open) {
        return fpres_canonical;
    }
    return pown_x4_faction_now();
}
/* The player the UI's discount lookup reads: slot k's player inside client k's presentation scope when X4
 * hands it its own player (player 1's object) and slot k has a company of its own, else the player it was
 * handed. Called by X4 through the entry stub, on whichever thread asks. */
static __attribute__((noinline)) unsigned char *pown_lookup(unsigned char *player) {
    pown_state *s = pown_current();
    const unsigned slot = pown_scope_slot();
    unsigned char *one = s->one_test ? s->one_test() : pslot_p1;
    if (slot < 2 || !player || player != one) {
        return player;
    }
    unsigned char *own = pown_player(slot), *mine = pown_slot_faction(slot);
    if (!own || !mine || mine == pown_canonical()) {
        return player; /* coop (one faction for all): the menu shows X4's player's, as before */
    }
    InterlockedIncrement64(&s->looked[slot]);
    return own;
}

/* Slot k's ship now (the same on every client), else NULL. */
static unsigned char *pown_ship(unsigned k) {
    pown_state *s = pown_current();
    if (s->ship_test) {
        return s->ship_test(k);
    }
    if (k < 1 || k > pilot_slot_count || k > PILOT_SLOTS || !pilot_slots[k - 1].runtime) {
        return NULL;
    }
    return uirep_component(pilot_slots[k - 1].runtime);
}
/* The buyer the trade menu's unit price is asked for (S3): slot k's ship inside client k's presentation
 * scope when X4 hands its own player (player 1's object) and slot k has a company of its own, so the
 * station's discount for slot k's company is the one shown, as the simulation's trade by that ship pays it;
 * else the buyer X4 handed. Called by X4 through the price stubs, on the UI thread. */
static __attribute__((noinline)) unsigned char *pown_buyer(unsigned char *player) {
    pown_state *s = pown_current();
    const unsigned slot = pown_scope_slot();
    unsigned char *one = s->one_test ? s->one_test() : pslot_p1;
    if (slot < 2 || !player || player != one) {
        return player;
    }
    unsigned char *ship = pown_ship(slot), *mine = pown_slot_faction(slot);
    if (!ship || !mine || mine == pown_canonical()) {
        return player; /* coop: X4's player faction for all, as before */
    }
    InterlockedIncrement64(&s->priced[slot]);
    return ship;
}

/* ---- Install and restore ---- */

/* X4's bytes back at every site that still holds ours; the state's why says when one was refused. */
static void pown_uninstall(void) {
    pown_state *s = pown_current();
    if (!s->installed) {
        return;
    }
    int ok = 1;
    ok &= pown_entry_swap(s->page, 0);
    for (unsigned i = 0; s->prices_in && i < POWN_PRICES; i++) {
        ok &= pown_price_swap(s->page, i, 0);
    }
    for (unsigned i = 0; i < POWN_SITES; i++) {
        ok &= pown_site_swap(i, s->patched[i], 0);
    }
    if (ok) {
        s->installed = s->prices_in = 0;
    } else {
        s->why = "restore_refused";
    }
}
/* The stub page, then the nine sites, the lookup's entry and the menu's two unit-price calls. On the UI
 * thread before the first tick, so no simulation code runs inside the functions. */
static int pown_install(void) {
    pown_state *s = pown_current();
    if (s->installed) {
        return 1;
    }
    if (GetCurrentThreadId() != ui_thread) {
        s->why = "thread";
        return 0;
    }
    if (!pown_pins()) {
        s->why = "pins";
        return 0;
    }
    if (!s->page && !(s->page = pown_alloc_page())) {
        s->why = "page";
        return 0;
    }
    if (!pown_stubs_write(s->page, pown_filing, pown_lookup, pown_buyer)) {
        s->why = "page_protect";
        return 0;
    }
    for (unsigned i = 0; i < POWN_SITES; i++) {
        pown_site_call(i, s->page, s->patched[i]);
    }
    s->installed = 1;
    for (unsigned i = 0; i < POWN_SITES; i++) {
        if (!pown_site_swap(i, s->patched[i], 1)) {
            s->why = "site_write";
            pown_uninstall();
            return 0;
        }
    }
    if (!pown_entry_swap(s->page, 1)) {
        s->why = "lookup_write";
        pown_uninstall();
        return 0;
    }
    s->prices_in = 1;
    for (unsigned i = 0; i < POWN_PRICES; i++) {
        if (!pown_price_swap(s->page, i, 1)) {
            s->why = "price_write";
            pown_uninstall();
            return 0;
        }
    }
    return 1;
}

/* ---- Arming ---- */

/* gate.price_owner(1): before the first tick. 1 = armed. */
static int pown_arm(void) {
    pown_state *s = pown_current();
    if (s->armed) {
        return 1;
    }
    if (!pnat_base) {
        s->why = "no_image";
        return 0;
    }
    s->asked = s->same = s->unowned = 0;
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        s->filed[k] = s->looked[k] = s->priced[k] = 0;
    }
    if (!pown_install()) {
        return 0;
    }
    s->armed = 1;
    s->why = "-";
    return 1;
}
/* At the session's end: X4's bytes back; stays armed when a site was refused. */
static void pown_restore(void) {
    pown_state *s = pown_current();
    if (!s->armed) {
        return;
    }
    pown_uninstall();
    if (!s->installed) {
        s->armed = 0;
    }
}

/* ---- Status ---- */

/* A list of slots 2..8's counters: key=a,b,c,... */
static void pown_status_list(status_row *row, const char *key, const volatile LONG64 *counts) {
    status_key(row, key);
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        if (k > 2) {
            status_append_char(row, ',');
        }
        status_append_i64(row, counts[k]);
    }
}
static int pown_status(char *out, size_t capacity) {
    pown_state *s = pown_current();
    status_row row = status_begin(out, capacity);
    LONG64 filed = 0, looked = 0, priced = 0;
    for (unsigned k = 2; k <= PILOT_SLOTS; k++) {
        filed += s->filed[k];
        looked += s->looked[k];
        priced += s->priced[k];
    }
    status_int(&row, "armed", s->armed);
    status_int(&row, "installed", s->installed);
    status_i64(&row, "asked", s->asked);
    status_i64(&row, "filed", filed);
    status_i64(&row, "same", s->same);
    status_i64(&row, "unowned", s->unowned);
    pown_status_list(&row, "filed_by", s->filed);
    status_i64(&row, "looked", looked);
    pown_status_list(&row, "looked_by", s->looked);
    status_i64(&row, "priced", priced);
    pown_status_list(&row, "priced_by", s->priced);
    status_text(&row, "why", s->why);
    return status_end(&row);
}
