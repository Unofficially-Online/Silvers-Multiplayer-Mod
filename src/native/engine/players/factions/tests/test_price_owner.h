/* Price owner (players/factions/price_owner.h, synthetic; no game runs here): the faction a player's price
 * modifiers are filed for. Own companies: slot 2's player files under slot 2's own faction (x4lan_player2),
 * the faction a slot 2 ship's trade at the station is keyed by; player 1's stays under X4's player faction;
 * coop: every slot under X4's player faction (unchanged). Client k's discount lookup reads slot k's player
 * in its presentation scope (own companies only), and its trade menu's unit price is asked for slot k's
 * ship (own companies only). The site table: x4/price_owner/test_sites.h. */

/* A synthetic world: three players, X4's player faction and two own factions. */
typedef struct tpown_world {
    unsigned char p1[64], p2[64], p3[64]; /* the players of slots 1..3 */
    unsigned char ship2[64], ship3[64];   /* slots 2 and 3's ships */
    unsigned char player[64];             /* X4's player faction (player 1's company) */
    unsigned char own2[64], own3[64];     /* slots 2 and 3's own factions (x4lan_player2, x4lan_player3) */
    unsigned char *now;                   /* X4's player faction as it stands (a faction scope moves it) */
    int coop;                             /* 1: every slot's ship is X4's player faction's */
    int unowned;                          /* 1: slot 3 has no ship (no faction) */
    unsigned scope;                       /* the presentation scope's slot on this client (0: none) */
} tpown_world;
static tpown_world *tpown_get(void) {
    static tpown_world world;
    return &world;
}

static unsigned tpown_scope(void) {
    return tpown_get()->scope;
}
static unsigned char *tpown_one(void) {
    return tpown_get()->p1;
}
static unsigned char *tpown_canonical(void) {
    return tpown_get()->player;
}
static unsigned char *tpown_now(void) {
    return tpown_get()->now;
}
static unsigned char *tpown_player_of(unsigned k) {
    return k == 2 ? tpown_get()->p2 : k == 3 ? tpown_get()->p3 : NULL;
}
static unsigned char *tpown_ship_of(unsigned k) {
    if ((k != 2 && k != 3) || (k == 3 && tpown_get()->unowned)) {
        return NULL;
    }
    return k == 2 ? tpown_get()->ship2 : tpown_get()->ship3;
}
static unsigned char *tpown_faction_of(unsigned k) {
    if ((k != 2 && k != 3) || (k == 3 && tpown_get()->unowned)) {
        return NULL;
    }
    return tpown_get()->coop ? tpown_get()->player : k == 2 ? tpown_get()->own2 : tpown_get()->own3;
}

#include "x4/price_owner/test_sites.h"

static void test_price_owner(void) {
    char out[640];
    pown_state *s = pown_current();
    tpown_world *w = tpown_get();
    s->now_test = tpown_now;
    s->player_test = tpown_player_of;
    s->faction_test = tpown_faction_of;
    s->asked = s->same = s->unowned = 0;
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        s->filed[k] = 0;
    }
    w->now = w->player;
    w->coop = 0;
    /* own companies: slot 2's discount is filed under slot 2's own faction, slot 3's under its own */
    assert(pown_filing(w->p2) == w->own2 && s->filed[2] == 1 && s->same == 0);
    assert(pown_filing(w->p3) == w->own3 && s->filed[3] == 1);
    /* player 1's: X4's player faction, as before */
    assert(pown_filing(w->p1) == w->player && s->same == 1 && s->filed[2] == 1);
    /* inside slot 3's faction scope (X4's player faction = slot 3's): slot 2's still its own */
    w->now = w->own3;
    assert(pown_filing(w->p2) == w->own2 && s->filed[2] == 2);
    assert(pown_filing(w->p1) == w->own3 && s->same == 2);
    w->now = w->player;
    /* coop: every slot's faction is X4's player faction: nothing changes */
    w->coop = 1;
    assert(pown_filing(w->p2) == w->player && pown_filing(w->p3) == w->player);
    assert(s->filed[2] == 2 && s->filed[3] == 1 && s->same == 4 && s->asked == 7);
    /* a slot's player without a faction (its ship gone): X4's answer, counted; no player: X4's answer */
    w->coop = 0;
    w->unowned = 1;
    assert(pown_filing(w->p3) == w->player && s->unowned == 1 && s->filed[3] == 1);
    w->unowned = 0;
    assert(pown_filing(NULL) == w->player && s->same == 5);
    /* the status row names the counters by slot */
    assert(pown_status(out, sizeof(out)) > 0);
    assert(strstr(out, "filed=3 ") && strstr(out, "same=5 ") && strstr(out, "filed_by=2,1,0,0,0,0,0 "));
    /* S2: client 2's trade menu (its presentation scope) handed X4's player reads slot 2's player */
    s->scope_test = tpown_scope;
    s->one_test = tpown_one;
    s->canonical_test = tpown_canonical;
    w->scope = 0;
    assert(pown_lookup(w->p1) == w->p1 && s->looked[2] == 0); /* client 1, or outside a scope */
    w->scope = 2;
    assert(pown_lookup(w->p1) == w->p2 && s->looked[2] == 1);
    assert(pown_lookup(w->p3) == w->p3 && pown_lookup(NULL) == NULL); /* another player: as handed */
    w->scope = 3;
    assert(pown_lookup(w->p1) == w->p3 && s->looked[3] == 1);
    w->unowned = 1; /* slot 3 without a faction: as handed */
    assert(pown_lookup(w->p1) == w->p1 && s->looked[3] == 1);
    w->unowned = 0;
    w->coop = 1; /* coop: X4's player's, as before */
    assert(pown_lookup(w->p1) == w->p1 && s->looked[3] == 1);
    w->coop = 0;
    w->scope = 0;
    assert(pown_status(out, sizeof(out)) > 0);
    assert(strstr(out, "looked=2 ") && strstr(out, "looked_by=1,1,0,0,0,0,0 "));
    /* S3: client 2's trade menu's unit price (its presentation scope), handed X4's player, asks for slot 2's
     * ship */
    s->ship_test = tpown_ship_of;
    for (unsigned k = 0; k <= PILOT_SLOTS; k++) {
        s->priced[k] = 0;
    }
    assert(pown_buyer(w->p1) == w->p1 && s->priced[2] == 0); /* client 1, or outside a scope */
    w->scope = 2;
    assert(pown_buyer(w->p1) == w->ship2 && s->priced[2] == 1);
    assert(pown_buyer(w->p2) == w->p2 && pown_buyer(NULL) == NULL); /* another buyer: as handed */
    w->scope = 3;
    assert(pown_buyer(w->p1) == w->ship3 && s->priced[3] == 1);
    w->unowned = 1; /* slot 3 without a ship: as handed */
    assert(pown_buyer(w->p1) == w->p1 && s->priced[3] == 1);
    w->unowned = 0;
    w->coop = 1; /* coop: X4's player's price, as before */
    assert(pown_buyer(w->p1) == w->p1 && s->priced[3] == 1);
    w->coop = 0;
    w->scope = 0;
    assert(pown_status(out, sizeof(out)) > 0);
    assert(strstr(out, "priced=2 ") && strstr(out, "priced_by=1,1,0,0,0,0,0 "));
    s->ship_test = NULL;
    s->scope_test = NULL;
    s->one_test = NULL;
    s->canonical_test = NULL;
    test_pown_sites();
    s->now_test = NULL;
    s->player_test = NULL;
    s->faction_test = NULL;
}
