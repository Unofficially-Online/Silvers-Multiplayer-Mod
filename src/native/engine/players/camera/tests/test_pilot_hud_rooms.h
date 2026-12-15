/* A guest subscribes only inside the presentation scope and preserves existing listeners. */
#include "x4/tests/test_room_scanner.h"

static void tphr_check_add(tphr_fixture *w) {

    tphr_listen(w->rooms[0], w->scanners[0], 1);

    InterlockedExchange(&pres_open, 0);
    phr_scope_pass();
    assert(!phr_passes && !tphr_adds);

    InterlockedExchange(&pres_open, 1);
    phr_scope_pass();
    assert(phr_collects == 1 && tphr_adds == 4 && phr_added_n == 4 && phr_nheld == 2 &&
           phr_last_scanners == 2 && tphr_frees == 1 && tphr_allocs == 1);
    assert(phr_listens(w->rooms[1], w->scanners[0]) == 1 && phr_listens(w->rooms[2], w->scanners[2]) == 1 &&
           !phr_listens(w->rooms[1], w->scanners[1]) && !phr_listens(w->rooms[1], w->stranger));

    tphr_rooms_of[1][2] = w->rooms[3];
    for (unsigned i = 1; i < PHR_EVERY; i++) {
        phr_scope_pass();
    }
    assert(phr_collects == 1 && tphr_adds == 4);
    phr_scope_pass();
    assert(phr_collects == 2 && tphr_adds == 6 && phr_nheld == 3 &&
           phr_listens(w->rooms[3], w->scanners[0]) == 1 && phr_last_room == 0x440003u &&
           phr_last_listeners == 2);

    tphr_rooms_of[1][3] = w->rooms[0];
    for (unsigned i = 0; i < PHR_EVERY; i++) {
        phr_scope_pass();
    }
    assert(tphr_adds == 7 && phr_listens(w->rooms[0], w->scanners[2]) == 1);
}

static void tphr_check_move(tphr_fixture *w) {
    /* Room three vanished from the ID map. The hidden fifth room refuses the add. */
    w->rooms[3][TPHR_CLASS] = 0;
    TPHR_PUT(w->p1, PHZ_PARENT, w->rooms[4]);
    phr_scope_pass();
    assert(tphr_removes == 5 && phr_removed_n == 5 && tphr_adds == 11 &&
           phr_listens(w->rooms[1], w->scanners[0]) == 0 && phr_listens(w->rooms[0], w->scanners[0]) == 1 &&
           phr_listens(w->rooms[0], w->scanners[2]) == 0);
    assert(phr_listens(w->rooms[4], w->scanners[0]) == 1 && phr_refused == 2 && phr_nheld == 1 &&
           phr_held[0].room == w->rooms[4]);

    assert(phr_room_listened(w->npc) == 2);
    TPHR_PUT(w->npc, PHZ_PARENT, w->rooms[5]);
    assert(phr_room_listened(w->npc) == 0);
    TPHR_PUT(w->npc, PHZ_PARENT, w->station);
    assert(phr_room_listened(w->npc) == -1);

    const LONG64 collects = phr_collects;
    TPHR_PUT(w->manager, PHZ_MANAGER_PLAYER, w->other);
    for (unsigned i = 0; i <= PHR_EVERY; i++) {
        phr_scope_pass();
    }
    assert(phr_collects == collects);
    char status[160];
    assert(phr_status(status, sizeof(status)) > 0 && strstr(status, " hud_rooms=1/") &&
           strstr(status, "/2/2/0/440004:2"));
}
#undef TPHR_PUT

static void test_pilot_hud_rooms(void) {
    static tphr_fixture storage;
    tphr_fixture *w = &storage;
    unsigned char *const saved_p1 = pslot_p1, **const saved_at = phz_manager_at;
    const int saved_phz = phz_on, saved_on = phr_on;
    const LONG saved_open = pres_open;
    const void *saved_vt[PHR_VTABLES];
    memcpy(saved_vt, phr_vt, sizeof(saved_vt));
    phr_room_fn const saved_added = phr_added, saved_removed = phr_removed;
    phr_collect_fn const saved_collect = phr_collect;
    phr_free_fn const saved_free = phr_free;
    void *(*const saved_lookup)(uint64_t) = phr_lookup;
    tphr_setup_rooms(w);
    tphr_setup_manager(w);
    unsigned char *manager_at = w->manager;
    pslot_p1 = w->p1;
    phz_manager_at = &manager_at;
    phz_on = 1;
    phr_on = 1;
    memset(phr_vt, 0, sizeof(phr_vt));
    phr_vt[0] = w->scanner_vt;
    phr_added = tphr_added;
    phr_removed = tphr_removed;
    phr_collect = tphr_collect;
    phr_free = tphr_free;
    phr_lookup = tphr_lookup;
    phr_reset();
    tphr_adds = tphr_removes = tphr_frees = tphr_allocs = 0;
    tphr_check_add(w);
    tphr_check_move(w);
    pslot_p1 = saved_p1;
    phz_manager_at = saved_at;
    phz_on = saved_phz;
    phr_on = saved_on;
    InterlockedExchange(&pres_open, saved_open);
    memcpy(phr_vt, saved_vt, sizeof(saved_vt));
    phr_added = saved_added;
    phr_removed = saved_removed;
    phr_collect = saved_collect;
    phr_free = saved_free;
    phr_lookup = saved_lookup;
    phr_reset();
}
