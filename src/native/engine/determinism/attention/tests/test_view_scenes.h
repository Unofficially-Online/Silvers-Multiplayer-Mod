/* native_gate_view_scenes: the sector table (slot order, sticky, grace, full), the anchors with the native rule,
 * slot 943's answers, the extra steps, creation with B's arguments, and what a stop leaves. */
enum {
    TEST_VSC_SECTORS = 5,
    TEST_VSC_SHIPS = 6
};
static __declspec(align(16)) unsigned char test_vsc_sectors[TEST_VSC_SECTORS][0x200],
        test_vsc_zones[TEST_VSC_SECTORS][0x200], test_vsc_ships[TEST_VSC_SHIPS][0x200],
        test_vsc_clusters[2][0x200];
static __declspec(align(16)) unsigned char test_vsc_scene_store[3][0x80];
static void *test_vsc_vtable[0x11e8 / 8 + 1];
static char test_vsc_class(void *o, int klass) {
    const unsigned char *p = o;
    if (klass == 0x58) {
        return p >= test_vsc_sectors[0] && p < test_vsc_sectors[0] + sizeof(test_vsc_sectors);
    }
    if (klass == 0x6d) {
        return p >= test_vsc_zones[0] && p < test_vsc_zones[0] + sizeof(test_vsc_zones);
    }
    if (klass == 0xf) {
        return p >= test_vsc_clusters[0] && p < test_vsc_clusters[0] + sizeof(test_vsc_clusters);
    }
    return 0;
}
static void test_vsc_link(unsigned char *child, void *parent) {
    void *vt = test_vsc_vtable;
    memset(child, 0, 0x200);
    memcpy(child, &vt, 8);
    memcpy(child + 0x70, &parent, 8);
}
/* Sectors 0..2 in cluster 0, 3..4 in cluster 1; zone k in sector k; ship k in zone k unless placed. */
static void test_vsc_world(void) {
    test_vsc_vtable[0x11e8 / 8] = (void *)test_vsc_class;
    test_vsc_link(test_vsc_clusters[0], NULL);
    test_vsc_link(test_vsc_clusters[1], NULL);
    for (unsigned k = 0; k < TEST_VSC_SECTORS; k++) {
        test_vsc_link(test_vsc_sectors[k], test_vsc_clusters[k < 3 ? 0 : 1]);
        test_vsc_link(test_vsc_zones[k], test_vsc_sectors[k]);
    }
    for (unsigned k = 0; k < TEST_VSC_SHIPS; k++) {
        test_vsc_link(test_vsc_ships[k], test_vsc_zones[k % TEST_VSC_SECTORS]);
        *(uint64_t *)(test_vsc_ships[k] + 8) = 0x5ca90u + k;
    }
}
static void test_vsc_place(unsigned ship, unsigned zone) {
    void *z = test_vsc_zones[zone];
    memcpy(test_vsc_ships[ship] + 0x70, &z, 8);
}
static void test_vsc_views(unsigned a, unsigned b, unsigned c, unsigned d) {
    const unsigned s[4] = {a, b, c, d};
    for (unsigned i = 0; i < 4; i++) {
        view_points[i] = x4_component_from_pointer(test_vsc_ships[s[i]]);
        view_ids[i] = 0x5ca90u + s[i];
    }
    view_count = 4;
    rc_view_sector58 = rc_ancestor(x4_component_pointer(view_points[0]), 0x58);
}
/* Stand-ins for the constructor, the anchor call, Scene::Step and slot 943's natives. */
static unsigned test_vsc_ctors;
static char test_vsc_name[16];
static uint64_t test_vsc_name_size, test_vsc_name_cap, test_vsc_ctor_unused;
static uint32_t test_vsc_ctor_counts[3];
static int test_vsc_ctor_fail;
static void *test_vsc_ctor(void *self, void *name, uint64_t unused, uint32_t a, uint32_t b, uint32_t c) {
    const vsc_name_t *n = name;
    memcpy(test_vsc_name, n->text, 16);
    test_vsc_name_size = n->size;
    test_vsc_name_cap = n->capacity;
    test_vsc_ctor_unused = unused;
    test_vsc_ctor_counts[0] = a;
    test_vsc_ctor_counts[1] = b;
    test_vsc_ctor_counts[2] = c;
    ++test_vsc_ctors;
    if (test_vsc_ctor_fail) {
        return NULL;
    }
    memset(self, 0, 0x50);
    return self;
}
static void *test_vsc_allocate(size_t size) {
    static unsigned next;
    assert(size == 0x50);
    return test_vsc_scene_store[(next++) % 2u + 1u];
}
static __declspec(align(16)) unsigned char test_vsc_more_store[VSC_EXTRA][0x80];
static unsigned test_vsc_more_next;
static void *test_vsc_allocate_more(size_t size) {
    assert(size == 0x50 && test_vsc_more_next < VSC_EXTRA);
    return test_vsc_more_store[test_vsc_more_next++];
}
static unsigned test_vsc_anchor_calls;
static unsigned char test_vsc_anchor_rebase;
static void *test_vsc_anchor_scene;
static LONG test_vsc_anchor_count;
static void test_vsc_anchor(void *scene, void **zone, unsigned char rebase) {
    /* The engine's: the zone held across the call, its own reference on the anchor. */
    test_vsc_anchor_count = *(LONG *)((unsigned char *)*zone + 0x40);
    memcpy((unsigned char *)scene + 0x40, zone, 8);
    InterlockedIncrement((volatile LONG *)((unsigned char *)*zone + 0x40));
    test_vsc_anchor_scene = scene;
    test_vsc_anchor_rebase = rebase;
    ++test_vsc_anchor_calls;
}
static void test_vsc_anchor_noref(void *scene, void **zone, unsigned char rebase) {
    (void)rebase;
    memcpy((unsigned char *)scene + 0x40, zone, 8);
}
static void *test_vsc_steps[8];
static double test_vsc_step_time;
static unsigned test_vsc_step_count;
static void test_vsc_step(void *scene, double time) {
    test_vsc_steps[test_vsc_step_count++ % 8u] = scene;
    test_vsc_step_time = time;
}
static void *test_vsc_native_answer;
static unsigned test_vsc_native_calls;
/* A fresh table: three scenes of our own (B, C, D), no sector, nothing pinned; A is `a`. */
static void test_vsc_fresh(void *a) {
    static __declspec(align(16)) unsigned char scenes[3][0x80];
    memset(scenes, 0, sizeof(scenes));
    memset(vsc_entries, 0, sizeof(vsc_entries));
    for (unsigned k = 0; k < 3; k++) {
        vsc_entries[k].scene = scenes[k];
    }
    memset(&vsc_a, 0, sizeof(vsc_a));
    vsc_a.scene = a;
    vsc_view_forget();
}
static void *test_vsc_native(void *zone) {
    (void)zone;
    ++test_vsc_native_calls;
    return test_vsc_native_answer;
}
static void test_view_scenes(void) {
    const int saved_latch = vsc_anchor_latch;
    vsc_anchor_latch = 0; /* X4's camera call for A first ('native'); 'latch' at the end */
    void *saved_points[VIEW_MAX];
    uint64_t saved_ids[VIEW_MAX];
    unsigned saved_count = view_count;
    void *saved_home = rc_view_sector58;
    void *saved_b;
    memcpy(saved_points, view_points, sizeof(saved_points));
    memcpy(saved_ids, view_ids, sizeof(saved_ids));
    memcpy(&saved_b, X4P(VSC_SCENE_B), 8);
    test_vsc_world();
    memset(test_vsc_scene_store, 0, sizeof(test_vsc_scene_store));
    void *b = test_vsc_scene_store[0];
    memcpy(X4P(VSC_SCENE_B), &b, 8);
    vsc_ctor_native = test_vsc_ctor;
    vsc_anchor_native = test_vsc_anchor;
    vsc_step_native = test_vsc_step;
    vsc_zone_native = test_vsc_native;
    vsc_highway_native = test_vsc_native;
    rid_allocate_native = test_vsc_allocate;
    vsc_created = 0;
    vsc_active = 0;
    vsc_steps = vsc_moves = vsc_rebases = vsc_assigns = vsc_releases = vsc_early = vsc_blocked_ticks =
            vsc_follows = vsc_pre = 0;
    vsc_blocked_now = 0;
    /* Creation: C and D with B's arguments, once; no scene B or a failed constructor refuses. */
    {
        void *none = NULL;
        memcpy(X4P(VSC_SCENE_B), &none, 8);
        assert(!vsc_create() && !test_vsc_ctors);
        memcpy(X4P(VSC_SCENE_B), &b, 8);
        test_vsc_ctor_fail = 1;
        assert(!vsc_create() && test_vsc_ctors == 1);
        test_vsc_ctor_fail = 0;
        test_vsc_ctors = 0;
        assert(vsc_create() && test_vsc_ctors == 2 && vsc_created);
        assert(!memcmp(test_vsc_name, "Cutscene\0", 9) && test_vsc_name_size == 8 &&
               test_vsc_name_cap == 15 && !test_vsc_ctor_unused);
        assert(test_vsc_ctor_counts[0] == 0x10000 && test_vsc_ctor_counts[1] == 0x10000 &&
               test_vsc_ctor_counts[2] == 0x10000);
        assert(vsc_entries[0].scene == b && vsc_entries[1].scene && vsc_entries[2].scene &&
               vsc_entries[1].scene != vsc_entries[2].scene && vsc_entries[1].scene != b);
        assert(vsc_extra[0] == vsc_entries[1].scene && vsc_extra[1] == vsc_entries[2].scene);
    }
    void *const sb = vsc_entries[0].scene, *const sc = vsc_entries[1].scene, *const sd = vsc_entries[2].scene;
    /* Slot order: slot 1's sector is A's and not in the table; each other sector takes the next scene. */
    test_vsc_views(0, 1, 2, 3);
    vsc_latch(1);
    assert(vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[1].sector == test_vsc_sectors[2] &&
           vsc_entries[2].sector == test_vsc_sectors[3]);
    assert(vsc_entries[0].view == 1 && vsc_entries[1].view == 2 && vsc_entries[2].view == 3 &&
           vsc_entries[0].point == test_vsc_ships[1] && vsc_assigns == 3 && !vsc_blocked_now);
    /* Two slots in one sector: one scene, the first in slot order. In slot 1's sector: none. */
    {
        vsc_entry_t held[VSC_ENTRIES];
        memcpy(held, vsc_entries, sizeof(held));
        for (unsigned k = 0; k < VSC_ENTRIES; k++) {
            vsc_entries[k].sector = NULL;
            vsc_entries[k].released = 0;
        }
        test_vsc_place(5, 1);
        test_vsc_views(0, 1, 5, 0);
        vsc_latch(2);
        assert(vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[0].view == 1 &&
               !vsc_entries[1].sector && !vsc_entries[2].sector);
        memcpy(vsc_entries, held, sizeof(held));
        test_vsc_place(5, 0);
        vsc_assigns = 3;
    }
    /* Sticky: order and positions change, a sector keeps its scene. */
    test_vsc_views(0, 3, 2, 1);
    vsc_latch(3);
    assert(vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[1].sector == test_vsc_sectors[2] &&
           vsc_entries[2].sector == test_vsc_sectors[3]);
    assert(vsc_entries[0].view == 3 && vsc_entries[1].view == 2 && vsc_entries[2].view == 1 &&
           vsc_assigns == 3 && !vsc_releases);
    /* A view point that held its scene alone and goes to a sector without one takes it along: no release, no wait,
     * although no scene is free; and back again the same way. */
    {
        test_vsc_place(3, 4);
        vsc_latch(4);
        assert(vsc_entries[2].sector == test_vsc_sectors[4] && vsc_entries[2].view == 1 &&
               vsc_entries[2].point == test_vsc_ships[3] && !vsc_entries[2].released);
        assert(vsc_follows == 1 && !vsc_releases && vsc_assigns == 3 && !vsc_blocked_now &&
               vsc_entries[2].scene == sd);
        assert(vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[1].sector == test_vsc_sectors[2]);
        vsc_latch(4);
        assert(vsc_follows == 1 &&
               vsc_entries[2].sector == test_vsc_sectors[4]); /* the same latch again: nothing */
        test_vsc_place(3, 3);
        vsc_latch(5);
        assert(vsc_entries[2].sector == test_vsc_sectors[3] && vsc_follows == 2 && !vsc_releases);
        /* Not alone: the other view point keeps the scene, the one that left asks for a new one (none free here). */
        test_vsc_place(2, 3);
        vsc_latch(6);
        assert(!vsc_entries[1].sector && vsc_entries[1].released == 6 && vsc_releases == 1 &&
               vsc_entries[2].view == 1);
        test_vsc_place(2, 4);
        vsc_latch(7);
        assert(vsc_entries[2].sector == test_vsc_sectors[3] && vsc_follows == 2 && vsc_blocked_now == 1 &&
               !vsc_entries[1].sector);
        /* Into a sector that has a scene: that one's; nothing is taken along. */
        test_vsc_place(2, 2);
        vsc_latch(8);
        test_vsc_place(2, 1);
        vsc_latch(9);
        assert(vsc_follows == 2 && vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[0].view == 2 &&
               !vsc_entries[1].sector);
        /* Into view point 1's sector: no scene of the table, nothing to take along. */
        test_vsc_place(3, 0);
        vsc_latch(10);
        assert(vsc_follows == 2 && !vsc_entries[2].sector);
        /* As it was before this block. */
        test_vsc_place(2, 2);
        test_vsc_place(3, 3);
        vsc_entries[1].sector = test_vsc_sectors[2];
        vsc_entries[1].released = 0;
        vsc_entries[2].sector = test_vsc_sectors[3];
        vsc_entries[2].released = 0;
        vsc_releases = 0;
        vsc_blocked_ticks = 0;
        vsc_assigns = 3;
        vsc_latch(11);
        assert(vsc_entries[0].view == 3 && vsc_entries[1].view == 2 && vsc_entries[2].view == 1 &&
               vsc_assigns == 3 && !vsc_releases && !vsc_blocked_now);
    }
    /* A sector left gives its scene back, which waits: a new sector finds none free and is counted; then it moves in. */
    test_vsc_place(1, 4);
    test_vsc_views(0, 1, 2, 3);
    vsc_latch(100);
    assert(!vsc_entries[0].sector && vsc_entries[0].released == 100 && vsc_releases == 1);
    assert(vsc_blocked_now == 1 && vsc_blocked_ticks == 1 && vsc_entries[1].sector == test_vsc_sectors[2] &&
           vsc_entries[2].sector == test_vsc_sectors[3]);
    vsc_latch(100 + VSC_GRACE - 1u);
    assert(!vsc_entries[0].sector && vsc_blocked_now == 1 && vsc_blocked_ticks == 2);
    vsc_latch(100 + VSC_GRACE);
    assert(vsc_entries[0].sector == test_vsc_sectors[4] && vsc_entries[0].view == 1 &&
           !vsc_entries[0].released && !vsc_blocked_now && vsc_assigns == 4);
    /* A view point gone (ID no longer its own) holds nothing. */
    {
        const uint64_t id = view_ids[3];
        view_ids[3] = id + 1u;
        vsc_latch(100 + VSC_GRACE + 1u);
        assert(!vsc_entries[2].sector && vsc_releases == 2);
        view_ids[3] = id;
        vsc_latch(100 + 2u * VSC_GRACE + 1u);
        assert(vsc_entries[2].sector == test_vsc_sectors[3]);
    }
    /* Early reuse: a released scene whose system still counts a body, or still has one active, waits; empty, it is
     * free before the grace. The scenes above had no readable system (+0x20 zero) and waited the whole grace. */
    {
        static __declspec(align(16)) unsigned char system[0x700];
        memset(system, 0, sizeof(system));
        unsigned char *const scene = vsc_entries[2].scene;
        void *const sys = system, *saved = NULL;
        memcpy(&saved, scene + 0x20, 8);
        memcpy(scene + 0x20, &sys, 8);
        *(uint32_t *)(system + 0x28) = 1u;
        const uint64_t t = 100 + 2u * VSC_GRACE + 10u, early = vsc_early, assigns = vsc_assigns,
                       blocked = vsc_blocked_ticks;
        const uint64_t id = view_ids[3];
        view_ids[3] = id + 1u;
        vsc_latch(t);
        view_ids[3] = id;
        assert(!vsc_entries[2].sector && vsc_entries[2].released == t);
        vsc_latch(t + 1u);
        assert(!vsc_entries[2].sector && vsc_blocked_now == 1 && vsc_early == early);
        *(uint32_t *)(system + 0x28) = 0u;
        *(uint64_t *)(system + 0x680) = 1u;
        vsc_latch(t + 2u);
        assert(!vsc_entries[2].sector && vsc_blocked_now == 1 && vsc_blocked_ticks == blocked + 2u);
        *(uint64_t *)(system + 0x680) = 0u;
        vsc_latch(t + 3u);
        assert(vsc_entries[2].sector == test_vsc_sectors[3] && vsc_entries[2].view == 3 &&
               !vsc_entries[2].released);
        assert(!vsc_blocked_now && vsc_early == early + 1u && vsc_assigns == assigns + 1u &&
               vsc_entries[0].sector == test_vsc_sectors[4] && vsc_entries[1].sector == test_vsc_sectors[2]);
        /* Released empty: free at once, in the same frame a new sector asks. */
        test_vsc_place(3, 0);
        vsc_latch(t + 4u);
        assert(!vsc_entries[2].sector && vsc_entries[2].released == t + 4u);
        test_vsc_place(3, 3);
        vsc_latch(t + 5u);
        assert(vsc_entries[2].sector == test_vsc_sectors[3] && vsc_early == early + 2u);
        memcpy(scene + 0x20, &saved, 8);
    }
    /* Anchors: first set without a rebase; in the same cluster with one; across clusters without; the same zone not at all. */
    {
        LONG before = *(LONG *)(test_vsc_zones[4] + 0x40);
        vsc_entry_t *e = &vsc_entries[0];
        e->point = test_vsc_ships[1];
        test_vsc_place(1, 4); /* sector 4, cluster 1 */
        vsc_anchor(e);
        assert(test_vsc_anchor_calls == 1 && test_vsc_anchor_scene == sb && !test_vsc_anchor_rebase &&
               *(void **)((unsigned char *)sb + 0x40) == test_vsc_zones[4]);
        assert(test_vsc_anchor_count == before + 1 && *(LONG *)(test_vsc_zones[4] + 0x40) == before + 1 &&
               vsc_moves == 1 && !vsc_rebases); /* the scene's reference stays, ours went */
        vsc_anchor(e);
        assert(test_vsc_anchor_calls == 1);
        test_vsc_place(1, 3);
        vsc_anchor(e);
        assert(test_vsc_anchor_calls == 2 && test_vsc_anchor_rebase == 1 &&
               vsc_rebases == 1); /* sector 3: cluster 1 */
        test_vsc_place(1, 2);
        vsc_anchor(e);
        assert(test_vsc_anchor_calls == 3 && !test_vsc_anchor_rebase &&
               vsc_rebases == 1); /* sector 2: cluster 0 */
        /* A zone in state 1 goes to 2 while held, as the native call site does. */
        *(LONG *)(test_vsc_zones[1] + 0x44) = 1;
        test_vsc_place(1, 1);
        vsc_anchor(e);
        assert(*(LONG *)(test_vsc_zones[1] + 0x44) == 2);
        /* The call must leave its own reference: none is a failure, not a release. */
        vsc_anchor_native = test_vsc_anchor_noref;
        rc_failures = 0;
        test_vsc_place(1, 0);
        vsc_anchor(e); /* zone 0: nobody else holds it */
        assert(rc_failures == 1 && !strcmp(rc_stage, "scene_anchor_ref"));
        vsc_anchor_native = test_vsc_anchor;
        rc_failures = 0;
        rc_stage = "idle";
        test_vsc_place(1, 4);
    }
    /* A whole frame: creation once, the table, an anchor per held scene; a failed creation fails the frame. */
    {
        vsc_created = 0;
        test_vsc_ctor_fail = 1;
        InterlockedExchange(&vsc_active, 0);
        assert(!vsc_frame(200) && !vsc_active);
        test_vsc_ctor_fail = 0;
        test_vsc_ctors = 0;
        memset(test_vsc_scene_store, 0, sizeof(test_vsc_scene_store));
        vsc_releases = 0;
        test_vsc_views(0, 1, 2, 3);
        test_vsc_place(1, 1);
        test_vsc_anchor_calls = 0;
        assert(vsc_frame(201) && vsc_active == 1 && test_vsc_ctors == 2 && test_vsc_anchor_calls == 3);
        assert(*(void **)((unsigned char *)vsc_entries[0].scene + 0x40) == test_vsc_zones[1] &&
               *(void **)((unsigned char *)vsc_entries[1].scene + 0x40) == test_vsc_zones[2] &&
               *(void **)((unsigned char *)vsc_entries[2].scene + 0x40) == test_vsc_zones[3]);
        assert(vsc_frame(202) && test_vsc_ctors == 2 && test_vsc_anchor_calls == 3); /* nothing moved */
    }
    /* The view points' latch asks before its refresh: the table and the anchors at once, for a sector the table did not
     * hold a moment ago; not before the scenes exist, not while stopped, not without view point 1. */
    {
        const uint64_t pre = vsc_pre, follows = vsc_follows;
        const unsigned anchors = test_vsc_anchor_calls;
        vsc_armed = 1;
        test_vsc_place(2, 4);
        vsc_before_refresh(203);
        assert(vsc_pre == pre + 1 && vsc_follows == follows + 1 &&
               vsc_entries[1].sector == test_vsc_sectors[4] && test_vsc_anchor_calls == anchors + 1);
        assert(*(void **)((unsigned char *)vsc_entries[1].scene + 0x40) == test_vsc_zones[4] &&
               vsc_zone_scene(test_vsc_zones[4]) == vsc_entries[1].scene);
        assert(vsc_frame(203) && vsc_follows == follows + 1 &&
               test_vsc_anchor_calls == anchors + 1); /* the frame's own call: nothing left to do */
        test_vsc_place(2, 2);
        vsc_created = 0;
        vsc_before_refresh(204);
        assert(vsc_pre == pre + 1 && vsc_entries[1].sector == test_vsc_sectors[4]);
        vsc_created = 1;
        InterlockedExchange(&vsc_active, 0);
        vsc_before_refresh(204);
        assert(vsc_pre == pre + 1);
        InterlockedExchange(&vsc_active, 1);
        {
            const uint64_t id = view_ids[0];
            view_ids[0] = id + 1u;
            vsc_before_refresh(204);
            view_ids[0] = id;
            assert(vsc_pre == pre + 1);
        }
        vsc_armed = 0;
        vsc_before_refresh(204);
        assert(vsc_pre == pre + 1);
        vsc_armed = 1;
        vsc_before_refresh(204);
        assert(vsc_pre == pre + 2 && vsc_entries[1].sector == test_vsc_sectors[2] &&
               vsc_follows == follows + 2);
        vsc_armed = 0;
    }
    /* View point 1 and the others. Here: view point 1 = ship 0 in sector 0 (A's), ship 1 in sector 1 (B), ship 2 in
     * sector 2 (C), ship 3 in sector 3 (D). */
    {
        static __declspec(align(16)) unsigned char scene_a[0x80];
        memset(scene_a, 0, sizeof(scene_a));
        const uint64_t keeps = vsc_keeps, releases = vsc_releases, follows = vsc_follows;
        void *z = NULL;
        void *const e2 = vsc_entries[2].scene; /* the frame above made the scenes anew */
        assert(!pres_open && !vsc_a.sector);
        vsc_a.scene = scene_a;
        vsc_latch_home(210, test_vsc_sectors[0]);
        assert(vsc_entries[0].view == 1 && vsc_entries[1].view == 2 && vsc_entries[2].view == 3 &&
               vsc_keeps == keeps);
        /* It arrives in a sector the table holds: the sector keeps its scene and view point 1 holds it first. */
        test_vsc_place(0, 1);
        vsc_latch_home(211, test_vsc_sectors[1]);
        assert(vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[0].view == 0 &&
               vsc_entries[0].point == test_vsc_ships[0]);
        assert(vsc_keeps == keeps + 1 && vsc_releases == releases && vsc_follows == follows &&
               vsc_zone_scene(test_vsc_zones[1]) == sb);
        vsc_latch_home(212, test_vsc_sectors[1]);
        assert(vsc_keeps == keeps + 1);
        /* ...and the other one may leave: the scene stays view point 1's sector's. */
        test_vsc_place(1, 0);
        vsc_latch_home(213, test_vsc_sectors[1]);
        assert(vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[0].view == 0 &&
               vsc_releases == releases);
        test_vsc_place(1, 1);
        test_vsc_place(0, 0);
        vsc_latch_home(214, test_vsc_sectors[0]);
        assert(vsc_entries[0].sector == test_vsc_sectors[1] && vsc_entries[0].view == 1 &&
               vsc_releases == releases);
        /* It leaves a sector another view point stays in, whose bodies are in A (anchored in sector 0): X4's anchor
         * call for A is not made and A is pinned to that sector. Ship 3 is the one that stays. */
        test_vsc_place(3, 0);
        vsc_latch_home(215, test_vsc_sectors[0]);
        assert(!vsc_entries[2].sector && vsc_releases == releases + 1);
        vsc_entries[2].released = 0;
        {
            void *anchor = test_vsc_zones[0];
            memcpy(scene_a + 0x40, &anchor, 8);
        }
        {
            const unsigned calls = test_vsc_anchor_calls;
            const uint64_t pins = vsc_pins, skips = vsc_anchor_skips;
            const LONG64 stubbed = rc_stub_calls[RC_VIEW_ANCHOR_CALL];
            z = test_vsc_zones[4];
            vsc_anchor_call(scene_a, &z, 0);
            assert(vsc_a.sector == test_vsc_sectors[0] && vsc_a.point == test_vsc_ships[3] &&
                   vsc_a.view == 3 && vsc_pins == pins + 1 && vsc_anchor_skips == skips + 1);
            assert(test_vsc_anchor_calls == calls && *(void **)(scene_a + 0x40) == test_vsc_zones[0] &&
                   rc_stub_calls[RC_VIEW_ANCHOR_CALL] == stubbed + 1);
            /* Pinned: X4's later calls for A are skipped too; another scene's call is X4's. */
            z = test_vsc_zones[3];
            vsc_anchor_call(scene_a, &z, 1);
            assert(test_vsc_anchor_calls == calls && vsc_anchor_skips == skips + 2 && vsc_pins == pins + 1);
            z = test_vsc_zones[2];
            vsc_anchor_call(sc, &z, 0);
            assert(test_vsc_anchor_calls == calls + 1 &&
                   *(void **)((unsigned char *)sc + 0x40) == test_vsc_zones[2]);
        }
        /* Slot 943 while A is pinned: its sector answers A; where X4 would answer A (view point 1's new sector), a
         * table scene is made at once when a view point is there; not in a client's presentation scope; nobody there: none. */
        {
            const uint64_t lazy = vsc_lazy, assigns = vsc_assigns;
            const unsigned calls = test_vsc_anchor_calls;
            test_vsc_native_answer = scene_a;
            test_vsc_native_calls = 0;
            assert(vsc_zone_scene(test_vsc_zones[0]) == scene_a && !test_vsc_native_calls);
            assert(!vsc_zone_scene(test_vsc_zones[4]) && vsc_lazy == lazy); /* nobody in sector 4 yet */
            test_vsc_place(0, 4);
            InterlockedExchange(&pres_open, 1);
            assert(!vsc_zone_scene(test_vsc_zones[4]) && vsc_lazy == lazy);
            InterlockedExchange(&pres_open, 0);
            assert(vsc_zone_scene(test_vsc_zones[4]) == e2 && vsc_lazy == lazy + 1 &&
                   vsc_assigns == assigns + 1);
            assert(vsc_entries[2].sector == test_vsc_sectors[4] && vsc_entries[2].view == 0 &&
                   vsc_entries[2].point == test_vsc_ships[0]);
            assert(test_vsc_anchor_calls == calls + 1 &&
                   *(void **)((unsigned char *)e2 + 0x40) == test_vsc_zones[4]);
            assert(vsc_zone_scene(test_vsc_zones[4]) == e2 &&
                   vsc_lazy == lazy + 1); /* the table's from now on */
            test_vsc_native_answer = sb;
            assert(!vsc_zone_scene(test_vsc_zones[3])); /* X4's B is still none */
            test_vsc_native_answer = NULL;
            assert(!vsc_zone_scene(test_vsc_zones[3]));
        }
        /* The latch: A's holder is the view point in its sector, view point 1 holds its table scene; both anchored. */
        {
            const uint64_t unpins = vsc_unpins;
            const unsigned calls = test_vsc_anchor_calls;
            vsc_latch_home(216, test_vsc_sectors[4]);
            vsc_anchors();
            assert(vsc_a.sector == test_vsc_sectors[0] && vsc_a.point == test_vsc_ships[3] &&
                   vsc_a.view == 3 && vsc_unpins == unpins);
            assert(vsc_entries[2].sector == test_vsc_sectors[4] && vsc_entries[2].view == 0 &&
                   vsc_releases == releases + 1 && !vsc_blocked_now);
            assert(test_vsc_anchor_calls == calls); /* nothing moved */
            /* Nobody is left in A's sector: A is X4's own again. */
            test_vsc_place(3, 3);
            vsc_latch_home(217, test_vsc_sectors[4]);
            assert(!vsc_a.sector && vsc_unpins == unpins + 1 && vsc_blocked_now == 1);
            test_vsc_native_answer = scene_a;
            assert(vsc_zone_scene(test_vsc_zones[0]) == scene_a);
            /* View point 1 back in A's sector: X4's own again as well. */
            vsc_a.sector = test_vsc_sectors[0];
            test_vsc_place(0, 0);
            vsc_latch_home(218, test_vsc_sectors[0]);
            assert(!vsc_a.sector && vsc_unpins == unpins + 2 && !vsc_entries[2].sector &&
                   vsc_releases == releases + 2);
        }
        /* As it was before this block. */
        vsc_entries[2].sector = test_vsc_sectors[3];
        vsc_entries[2].released = 0;
        vsc_entries[2].view = 3;
        vsc_entries[2].point = test_vsc_ships[3];
        {
            void *anchor = test_vsc_zones[3];
            memcpy((unsigned char *)e2 + 0x40, &anchor, 8);
        }
        memset(&vsc_a, 0, sizeof(vsc_a));
        vsc_view_forget();
        vsc_latch_home(219, test_vsc_sectors[0]);
        assert(vsc_entries[0].view == 1 && vsc_entries[1].view == 2 && vsc_entries[2].view == 3 &&
               !vsc_blocked_now);
    }
    /* Slot 943: the table first; else native; a native B the table does not hold is no scene; a highway the same. */
    {
        void *const s_b = vsc_entries[0].scene, *const s_c = vsc_entries[1].scene,
                    *const main = (void *)0x1234;
        test_vsc_native_calls = 0;
        test_vsc_native_answer = main;
        assert(vsc_zone_scene(test_vsc_zones[1]) == s_b && vsc_zone_scene(test_vsc_zones[2]) == s_c &&
               vsc_highway_scene(test_vsc_zones[1]) == s_b && !test_vsc_native_calls);
        assert(vsc_zone_scene(test_vsc_zones[0]) == main && test_vsc_native_calls == 1);
        test_vsc_native_answer = s_b;
        assert(!vsc_zone_scene(test_vsc_zones[4]) && !vsc_highway_scene(test_vsc_zones[4]));
        test_vsc_native_answer = NULL;
        assert(!vsc_zone_scene(test_vsc_zones[4]));
        /* No scene from X4, or its B, for a sector a view point has just entered (before the latch): that sector's table scene
         * at once when one is free, not in a presentation scope; none free: no scene. View point 4 (ship 3) goes to sector 4;
         * its scene D is free (released, past the grace). Counted apart: lazyb=B/none. */
        for (unsigned round = 0; round < 2; round++) {
            void *const native = round ? s_b : NULL;
            const uint64_t lazy = vsc_lazy, lazy_b = vsc_lazy_b, lazy_none = vsc_lazy_none,
                           assigns = vsc_assigns;
            void *const s_d = vsc_entries[2].scene;
            test_vsc_place(3, 4);
            test_vsc_native_answer = native;
            assert(!vsc_zone_scene(test_vsc_zones[4]) && vsc_lazy == lazy); /* every scene held */
            vsc_entries[2].sector = NULL;
            vsc_entries[2].point = NULL;
            vsc_entries[2].released = 0;
            InterlockedExchange(&pres_open, 1);
            assert(!vsc_zone_scene(test_vsc_zones[4]) && vsc_lazy == lazy);
            InterlockedExchange(&pres_open, 0);
            assert(vsc_zone_scene(test_vsc_zones[4]) == s_d && vsc_lazy == lazy + 1 &&
                   vsc_assigns == assigns + 1);
            assert(round ? (vsc_lazy_b == lazy_b + 1 && vsc_lazy_none == lazy_none)
                         : (vsc_lazy_none == lazy_none + 1 && vsc_lazy_b == lazy_b));
            assert(vsc_entries[2].sector == test_vsc_sectors[4] && vsc_entries[2].view == 3 &&
                   vsc_entries[2].point == test_vsc_ships[3] &&
                   *(void **)((unsigned char *)s_d + 0x40) == test_vsc_zones[4]);
            assert(vsc_highway_scene(test_vsc_zones[4]) == s_d &&
                   vsc_lazy == lazy + 1); /* the table's from now on */
            /* The latch keeps it for view point 4 */
            vsc_latch_home(220 + round, test_vsc_sectors[0]);
            assert(vsc_entries[2].sector == test_vsc_sectors[4] && vsc_entries[2].view == 3);
            {
                char text[400];
                vsc_status(text, sizeof(text));
                assert(strstr(text, ",lazyb:"));
            }
            /* as it was */
            test_vsc_place(3, 3);
            vsc_entries[2].sector = test_vsc_sectors[3];
            vsc_entries[2].released = 0;
            vsc_entries[2].view = 3;
            vsc_entries[2].point = test_vsc_ships[3];
            {
                void *anchor = test_vsc_zones[3];
                memcpy((unsigned char *)s_d + 0x40, &anchor, 8);
            }
            test_vsc_native_answer = NULL;
        }
        /* Nobody in the sector: none, as X4 answers. */
        assert(!vsc_zone_scene(test_vsc_zones[4]));
    }
    /* The step: B, then C and D, at B's time. */
    {
        test_vsc_step_count = 0;
        vsc_steps = 0;
        LONG64 stubbed = rc_stub_calls[RC_VIEW_STEP_CALL];
        vsc_step(sb, 12.5);
        assert(test_vsc_step_count == 3 && test_vsc_steps[0] == sb && test_vsc_steps[1] == vsc_extra[0] &&
               test_vsc_steps[2] == vsc_extra[1] && test_vsc_step_time == 12.5 && vsc_steps == 2);
        assert(rc_stub_calls[RC_VIEW_STEP_CALL] == stubbed + 1);
    }
    /* Status names the slots, the anchors' IDs and the counters. */
    {
        *(uint64_t *)(test_vsc_zones[1] + 8) = 0xabc1;
        char text[320];
        vsc_status(text, sizeof(text));
        assert(strstr(text, "1,slots:2/3/4,anchors:abc1/") && strstr(text, ",steps:2,") &&
               strstr(text, ",early:2,blocked:") && strstr(text, ",follows:") && strstr(text, ",pre:") &&
               strstr(text, ",a:0/"));
    }
    /* Other modules can tell C and D from an unknown scene. */
    assert(vsc_extra[0] && vsc_extra[1]);
    /* The vtable entries: installed by compare and swap, a foreign value refused and reported, back at the end. */
    {
        *(void **)(X4P(VSC_ZONE_SLOT)) = X4P(VSC_ZONE);
        *(void **)(X4P(VSC_HIGHWAY_SLOT)) = X4P(VSC_HIGHWAY);
        assert(vsc_slots_native() && vsc_install() && vsc_installed && vsc_owned() && !vsc_slots_native());
        assert(*(void **)(X4P(VSC_ZONE_SLOT)) == (void *)vsc_zone_scene &&
               *(void **)(X4P(VSC_HIGHWAY_SLOT)) == (void *)vsc_highway_scene);
        *(void **)(X4P(VSC_ZONE_SLOT)) = (void *)1;
        assert(!vsc_owned() && !vsc_remove() && vsc_installed);
        *(void **)(X4P(VSC_ZONE_SLOT)) = (void *)vsc_zone_scene;
        *(void **)(X4P(VSC_HIGHWAY_SLOT)) = (void *)vsc_highway_scene;
        assert(vsc_owned());
        assert(vsc_remove() && !vsc_installed && vsc_slots_native() && vsc_remove());
        *(void **)(X4P(VSC_HIGHWAY_SLOT)) = (void *)1;
        assert(!vsc_install() && !vsc_installed && *(void **)(X4P(VSC_ZONE_SLOT)) == (void *)(X4P(VSC_ZONE)));
        *(void **)(X4P(VSC_HIGHWAY_SLOT)) = X4P(VSC_HIGHWAY);
    }
    /* A stop: nothing steps C or D any more, slot 943 answers natively even with the table still there. The scenes stay alive for teardown. */
    {
        void *const scene_c = vsc_extra[0];
        InterlockedExchange(&vsc_active, 0);
        test_vsc_step_count = 0;
        vsc_step(sb, 13.0);
        assert(test_vsc_step_count == 1 && test_vsc_steps[0] == sb);
        test_vsc_native_answer = sd;
        test_vsc_native_calls = 0;
        assert(vsc_zone_scene(test_vsc_zones[1]) == sd && test_vsc_native_calls == 1);
        assert(vsc_extra[0] == scene_c && vsc_entries[0].sector);
        (void)sc;
    }
    /* More than four pilot slots: one new scene per slot beyond the second (five slots: C, D, E), the entries past them have
     * none and are never handed out; with four slots' C and D a fourth further sector is blocked; the step takes every one. */
    {
        const unsigned saved_slots = pilot_slot_count;
        pilot_slot_count = 3;
        assert(vsc_extra_count() == 2);
        pilot_slot_count = 8;
        assert(vsc_extra_count() == 6 && VSC_EXTRA == 6u);
        test_vsc_world();
        for (unsigned i = 0; i < 5; i++) {
            view_points[i] = x4_component_from_pointer(test_vsc_ships[i]);
            view_ids[i] = 0x5ca90u + i;
        }
        view_count = 5;
        rc_view_sector58 = rc_ancestor(x4_component_pointer(view_points[0]), 0x58);
        rid_allocate_native = test_vsc_allocate_more;
        pilot_slot_count = 5;
        memset(vsc_entries, 0, sizeof(vsc_entries));
        memset((void *)vsc_extra, 0, sizeof(vsc_extra));
        vsc_created = 0;
        test_vsc_ctors = 0;
        test_vsc_more_next = 0;
        memset(test_vsc_more_store, 0, sizeof(test_vsc_more_store));
        assert(vsc_extra_count() == 3 && vsc_create() && test_vsc_ctors == 3 && vsc_entries[0].scene == b);
        for (unsigned k = 1; k <= 3; k++) {
            assert(vsc_entries[k].scene == test_vsc_more_store[k - 1] &&
                   vsc_extra[k - 1] == vsc_entries[k].scene);
        }
        for (unsigned k = 4; k < VSC_ENTRIES; k++) {
            assert(!vsc_entries[k].scene && !vsc_extra[k - 1]);
        }
        vsc_assigns = 0;
        vsc_blocked_now = 0;
        vsc_latch(1);
        assert(!vsc_blocked_now && vsc_assigns == 4);
        for (unsigned k = 0; k < 4; k++) {
            assert(vsc_entries[k].sector == test_vsc_sectors[k + 1] && vsc_entries[k].view == k + 1);
        }
        for (unsigned k = 4; k < VSC_ENTRIES; k++) {
            assert(!vsc_entries[k].sector);
        }
        InterlockedExchange(&vsc_active, 1);
        test_vsc_step_count = 0;
        vsc_steps = 0;
        vsc_step(sb, 14.0);
        InterlockedExchange(&vsc_active, 0);
        assert(test_vsc_step_count == 4 && test_vsc_steps[0] == sb && test_vsc_steps[3] == vsc_extra[2] &&
               vsc_steps == 3);
        pilot_slot_count = 4;
        memset(vsc_entries, 0, sizeof(vsc_entries));
        memset((void *)vsc_extra, 0, sizeof(vsc_extra));
        vsc_created = 0;
        test_vsc_ctors = 0;
        test_vsc_more_next = 0;
        assert(vsc_create() && test_vsc_ctors == 2 && !vsc_entries[3].scene);
        vsc_assigns = 0;
        vsc_blocked_now = 0;
        vsc_latch(2);
        assert(vsc_blocked_now == 1 && vsc_assigns == 3 && vsc_entries[2].sector == test_vsc_sectors[3] &&
               !vsc_entries[3].sector);
        pilot_slot_count = saved_slots;
    }
    /* 'latch': X4's camera call for A is skipped whatever zone it names (a client's camera in the target view of a ship
     * elsewhere); the latch anchors A at view point 1's zone, the same on every client; and when view point 1 leaves a
     * sector another view point stays in, A is pinned to that sector by the camera call's rule instead. */
    {
        static __declspec(align(16)) unsigned char latch_a[0x80];
        memset(latch_a, 0, sizeof(latch_a));
        memset(&vsc_a, 0, sizeof(vsc_a));
        vsc_a.scene = latch_a;
        memset(vsc_entries, 0, sizeof(vsc_entries));
        test_vsc_world();
        test_vsc_views(0, 1, 2, 3);
        view_count = 4;
        vsc_anchor_latch = 1;
        InterlockedExchange(&vsc_active, 1);
        {
            void *anchor = test_vsc_zones[0];
            memcpy(latch_a + 0x40, &anchor, 8);
        }
        const unsigned calls = test_vsc_anchor_calls;
        const uint64_t camera = vsc_anchor_camera, home = vsc_anchor_home, pins = vsc_pins;
        void *z = test_vsc_zones[3];
        vsc_anchor_call(latch_a, &z, 0); /* the camera looks into zone 3 */
        assert(test_vsc_anchor_calls == calls && vsc_anchor_camera == camera + 1 &&
               *(void **)(latch_a + 0x40) == test_vsc_zones[0]);
        vsc_anchors();
        assert(test_vsc_anchor_calls == calls && vsc_anchor_home == home); /* view point 1 still in zone 0 */
        test_vsc_place(0, 2);
        vsc_anchors(); /* it moves on: A goes along */
        assert(test_vsc_anchor_calls == calls + 1 && *(void **)(latch_a + 0x40) == test_vsc_zones[2] &&
               vsc_anchor_home == home + 1 && !vsc_a.sector);
        test_vsc_place(0, 4);
        vsc_anchors(); /* ship 2 stays in sector 2: pinned */
        assert(vsc_a.sector == test_vsc_sectors[2] && vsc_a.point == test_vsc_ships[2] &&
               vsc_pins == pins + 1 && *(void **)(latch_a + 0x40) == test_vsc_zones[2]);
        char text[512];
        vsc_status(text, sizeof(text));
        assert(strstr(text, ",anchor:latch/"));
        InterlockedExchange(&vsc_active, 0);
    }
    /* 'latch', the latch's order (3 Dec): view point 1 leaves a sector another view point stays in. The latch pins A to
     * that sector BEFORE the table is built, so the sector does not get a table scene while its bodies are in A, and
     * view point 1's new sector gets one instead. (Before: the table took the sector first, "tabled", never a pin.) */
    {
        static __declspec(align(16)) unsigned char latch_a[0x80];
        memset(latch_a, 0, sizeof(latch_a));
        test_vsc_fresh(latch_a);
        test_vsc_world();
        test_vsc_views(0, 1, 2, 3);
        vsc_anchor_latch = 1;
        InterlockedExchange(&vsc_active, 1);
        test_vsc_place(2, 0); /* ship 2 with view point 1 in sector 0 */
        {
            void *anchor = test_vsc_zones[0];
            memcpy(latch_a + 0x40, &anchor, 8);
        }
        vsc_latch_home(300, test_vsc_sectors[0]);
        vsc_anchors();
        assert(!vsc_a.sector && vsc_entries[0].sector == test_vsc_sectors[1] &&
               vsc_entries[1].sector == test_vsc_sectors[3]);
        const uint64_t pins = vsc_pins, latched = vsc_pins_latch, asked = vsc_pins_ask, assigns = vsc_assigns;
        test_vsc_place(0, 4);
        vsc_latch_home(301, test_vsc_sectors[4]); /* view point 1 to sector 4 (cluster 1) */
        assert(vsc_a.sector == test_vsc_sectors[0] && vsc_a.point == test_vsc_ships[2] && vsc_a.view == 2);
        assert(vsc_pins == pins + 1 && vsc_pins_latch == latched + 1 && vsc_pins_ask == asked);
        for (unsigned k = 0; k < VSC_ENTRIES; k++) {
            assert(vsc_entries[k].sector !=
                   test_vsc_sectors[0]); /* the stayer's sector: A's, no table scene */
        }
        assert(vsc_entries[2].sector == test_vsc_sectors[4] && vsc_entries[2].view == 0 &&
               vsc_assigns == assigns + 1); /* view point 1's: a table scene */
        {
            const unsigned calls = test_vsc_anchor_calls;
            vsc_anchors();
            assert(*(void **)(latch_a + 0x40) == test_vsc_zones[0] &&
                   *(void **)((unsigned char *)vsc_entries[2].scene + 0x40) == test_vsc_zones[4] &&
                   test_vsc_anchor_calls == calls + 1);
        }
        test_vsc_native_answer = latch_a;
        assert(vsc_zone_scene(test_vsc_zones[0]) == latch_a &&
               vsc_zone_scene(test_vsc_zones[4]) == vsc_entries[2].scene);
        vsc_latch_home(302, test_vsc_sectors[4]);
        assert(vsc_pins_latch == latched + 1 && vsc_a.sector == test_vsc_sectors[0]); /* nothing new */
        /* Slot 943's question first (view point 1's ship at its re-parent, before the latch): pinned there, its sector's table
         * scene at once (lazy); the latch after it finds nothing left to do. Not in a presentation scope; not for a sector
         * view point 1 is not in; not while A is pinned already. */
        test_vsc_fresh(latch_a);
        test_vsc_place(0, 0);
        test_vsc_place(2, 0);
        {
            void *anchor = test_vsc_zones[0];
            memcpy(latch_a + 0x40, &anchor, 8);
        }
        vsc_latch_home(310, test_vsc_sectors[0]);
        vsc_anchors();
        assert(!vsc_a.sector);
        const uint64_t lazy = vsc_lazy, pins2 = vsc_pins_ask;
        test_vsc_place(0, 4);
        InterlockedExchange(&pres_open, 1);
        assert(vsc_zone_scene(test_vsc_zones[4]) == latch_a && !vsc_a.sector);
        InterlockedExchange(&pres_open, 0);
        {
            void *const s = vsc_zone_scene(test_vsc_zones[4]);
            assert(s && s != latch_a && vsc_a.sector == test_vsc_sectors[0] &&
                   vsc_a.point == test_vsc_ships[2] && vsc_pins_ask == pins2 + 1 && vsc_lazy == lazy + 1);
            assert(*(void **)((unsigned char *)s + 0x40) == test_vsc_zones[4]);
            vsc_latch_home(311, test_vsc_sectors[4]);
            vsc_anchors();
            assert(vsc_a.sector == test_vsc_sectors[0] && vsc_zone_scene(test_vsc_zones[4]) == s &&
                   vsc_pins_latch == latched + 1 && vsc_pins_ask == pins2 + 1);
            for (unsigned k = 0; k < VSC_ENTRIES; k++) {
                assert(vsc_entries[k].sector != test_vsc_sectors[0]);
            }
        }
        /* View point 1 not in the asked sector (a slot's question in its own scope, for its new sector): no pin. */
        test_vsc_fresh(latch_a);
        test_vsc_place(0, 0);
        test_vsc_place(2, 0);
        {
            void *anchor = test_vsc_zones[0];
            memcpy(latch_a + 0x40, &anchor, 8);
        }
        vsc_latch_home(320, test_vsc_sectors[0]);
        test_vsc_place(2, 4);
        assert(vsc_zone_scene(test_vsc_zones[4]) == latch_a && !vsc_a.sector && vsc_pins_ask == pins2 + 1);
        /* Nobody stays (both ships to sector 4 in one tick, view point 1's question first): no pin, A's anchor moves to view
         * point 1's new zone at the question, before that body is made; the latch after it moves nothing more. */
        test_vsc_fresh(latch_a);
        test_vsc_place(0, 0);
        test_vsc_place(2, 0);
        {
            void *anchor = test_vsc_zones[0];
            memcpy(latch_a + 0x40, &anchor, 8);
        }
        vsc_latch_home(330, test_vsc_sectors[0]);
        vsc_anchors();
        {
            const uint64_t moved = vsc_anchor_ask;
            const unsigned calls = test_vsc_anchor_calls;
            test_vsc_place(0, 4);
            test_vsc_place(2, 4);
            assert(vsc_zone_scene(test_vsc_zones[4]) == latch_a && !vsc_a.sector &&
                   vsc_pins_ask == pins2 + 1);
            assert(*(void **)(latch_a + 0x40) == test_vsc_zones[4] && vsc_anchor_ask == moved + 1 &&
                   test_vsc_anchor_calls == calls + 1 && !test_vsc_anchor_rebase);
            assert(vsc_zone_scene(test_vsc_zones[4]) == latch_a &&
                   vsc_anchor_ask == moved + 1); /* there already: nothing */
            vsc_latch_home(331, test_vsc_sectors[4]);
            vsc_anchors();
            assert(test_vsc_anchor_calls == calls + 1 && !vsc_a.sector);
            for (unsigned k = 0; k < VSC_ENTRIES; k++) {
                assert(vsc_entries[k].sector != test_vsc_sectors[4]);
            }
        }
        /* 'native' keeps X4's camera call as the place of the pin: the latch pins nothing. */
        test_vsc_place(2, 0);
        test_vsc_place(0, 4);
        vsc_anchor_latch = 0;
        vsc_latch_home(321, test_vsc_sectors[4]);
        assert(!vsc_a.sector && vsc_pins_latch == latched + 1);
        vsc_anchor_latch = 1;
        test_vsc_native_answer = NULL;
        InterlockedExchange(&vsc_active, 0);
    }
    /* The pure lookup and the FPC's character (vsc_scene_of, vsc_fpc_rescene): the table, pinned A or X4's A; the character
     * moved into its zone's scene (the wrapper's scene and the character's system), not with an inner body, not without a
     * scene, nothing when it is there already or the group is not active. */
    {
        static __declspec(align(16)) unsigned char fa[0x80], fpc[0x300], wrapper[0x30], holder[0x28],
                character[0x190];
        memset(fa, 0, sizeof(fa));
        test_vsc_fresh(fa);
        test_vsc_world();
        test_vsc_views(0, 1, 2, 3);
        vsc_anchor_latch = 1;
        InterlockedExchange(&vsc_active, 1);
        vsc_armed = 1;
        vsc_latch_home(400, test_vsc_sectors[0]);
        unsigned char *const sb = vsc_entries[0].scene;
        assert(vsc_entries[0].sector == test_vsc_sectors[1]);
        void *const sys_a = (void *)0xa5a50000, *const sys_b = (void *)0xb5b50000;
        memcpy(fa + 0x20, &sys_a, 8);
        memcpy(sb + 0x20, &sys_b, 8);
        test_vsc_native_answer = fa;
        assert(vsc_scene_of(test_vsc_zones[1]) == sb && vsc_scene_of(test_vsc_zones[0]) == fa &&
               !vsc_scene_of(NULL));
        test_vsc_native_answer = sb;
        assert(!vsc_scene_of(test_vsc_zones[4]));
        test_vsc_native_answer = fa; /* X4's B: none */
        vsc_a.sector = test_vsc_sectors[0];
        assert(vsc_scene_of(test_vsc_zones[0]) == fa && !vsc_scene_of(test_vsc_zones[4]));
        vsc_a.sector = NULL;
        /* An FPC of ship 1's player (sector 1: scene B), its character made in A. */
        memset(fpc, 0, sizeof(fpc));
        memset(wrapper, 0, sizeof(wrapper));
        memset(holder, 0, sizeof(holder));
        memset(character, 0, sizeof(character));
        {
            void *p = test_vsc_ships[1], *w = wrapper, *h = holder, *c = character, *s = fa;
            memcpy(fpc + 0x70, &p, 8);
            fpc[0x81] = 1;
            memcpy(fpc + 0x270, &w, 8);
            memcpy(wrapper, &h, 8);
            memcpy(wrapper + 8, &s, 8);
            memcpy(holder + 8, &c, 8);
            memcpy(character + 0x18, &sys_a, 8);
            *(uint32_t *)(character + 0x180) = UINT32_MAX;
        }
        const LONG64 moved = vsc_fpc_moved, inner = vsc_fpc_inner, none = vsc_fpc_none;
        vsc_fpc_rescene(fpc);
        assert(*(void **)(wrapper + 8) == sb && *(void **)(character + 0x18) == sys_b &&
               vsc_fpc_moved == moved + 1);
        vsc_fpc_rescene(fpc);
        assert(vsc_fpc_moved == moved + 1); /* there already */
        test_vsc_place(1, 0);
        *(uint32_t *)(character + 0x180) = 7u;
        vsc_fpc_rescene(fpc); /* an inner body: left where it is */
        assert(*(void **)(wrapper + 8) == sb && *(void **)(character + 0x18) == sys_b &&
               vsc_fpc_inner == inner + 1);
        *(uint32_t *)(character + 0x180) = UINT32_MAX;
        vsc_fpc_rescene(fpc);
        assert(*(void **)(wrapper + 8) == fa && *(void **)(character + 0x18) == sys_a &&
               vsc_fpc_moved == moved + 2);
        test_vsc_place(1, 4);
        test_vsc_native_answer = NULL;
        vsc_fpc_rescene(fpc); /* no scene for sector 4: counted, kept */
        assert(*(void **)(wrapper + 8) == fa && vsc_fpc_none == none + 1);
        test_vsc_place(1, 1);
        fpc[0x81] = 0;
        vsc_fpc_rescene(fpc);
        assert(*(void **)(wrapper + 8) == fa);
        fpc[0x81] = 1; /* no character yet */
        InterlockedExchange(&vsc_active, 0);
        vsc_fpc_rescene(fpc);
        assert(*(void **)(wrapper + 8) == fa);
        InterlockedExchange(&vsc_active, 1);
        vsc_fpc_rescene(NULL);
        /* X4's answer in slot 2's scope (g_Universe+0x230 is P_2 there; 6 Dec): asked for a zone of view point 1's sector X4
         * answers none, or its B: A, as outside the scope, no table scene for it, and view point 1's walking character stays in
         * A. For P_2's own sector X4 answers A: not A, the table's scene. Outside a scope, and in slot 1's, X4's answer stays. */
        {
            const unsigned saved_scope = pstk_scope_slot;
            unsigned char *const saved_player = pslots[2].player;
            pslots[2].player = NULL;
            test_vsc_fresh(fa);
            test_vsc_world();
            test_vsc_views(0, 1, 0, 0);
            vsc_latch_home(500, test_vsc_sectors[0]);
            unsigned char *const s2 = vsc_entries[0].scene;
            assert(vsc_entries[0].sector == test_vsc_sectors[1] && !vsc_entries[1].sector);
            {
                void *anchor = test_vsc_zones[0];
                memcpy(fa + 0x40, &anchor, 8);
                memcpy(fa + 0x20, &sys_a, 8);
            }
            vsc_ask_count = vsc_ask_read = 0;
            vsc_scoped_home = vsc_scoped_other = 0;
            const uint64_t lazy = vsc_lazy, assigns = vsc_assigns, none_before = vsc_lazy_none;
            pstk_scope_slot = 2;
            test_vsc_native_answer = NULL;
            assert(vsc_zone_scene(test_vsc_zones[0]) == fa && vsc_highway_scene(test_vsc_zones[0]) == fa &&
                   vsc_scoped_home == 2);
            test_vsc_native_answer = s2;
            assert(vsc_zone_scene(test_vsc_zones[0]) == fa && vsc_scoped_home == 3); /* X4's B */
            test_vsc_native_answer = fa;
            assert(vsc_zone_scene(test_vsc_zones[0]) == fa && vsc_scoped_home == 3); /* A already */
            assert(vsc_zone_scene(test_vsc_zones[1]) == s2); /* the table's first */
            assert(vsc_lazy == lazy && vsc_assigns == assigns && vsc_lazy_none == none_before &&
                   !vsc_entries[1].sector && !vsc_scoped_other);
            /* view point 1's walker, its update asked in that scope: it stays where its ship's bodies are */
            {
                void *p = test_vsc_ships[0], *s = fa;
                memcpy(fpc + 0x70, &p, 8);
                memcpy(wrapper + 8, &s, 8);
                memcpy(character + 0x18, &sys_a, 8);
                fpc[0x81] = 1;
            }
            const LONG64 walked = vsc_fpc_moved;
            test_vsc_native_answer = NULL;
            vsc_fpc_rescene(fpc);
            assert(vsc_fpc_moved == walked && *(void **)(wrapper + 8) == fa &&
                   vsc_scene_of(test_vsc_zones[0]) == fa);
            /* P_2 has gone to sector 4, which the table does not hold yet: X4's A (P_2's sector) is not the answer, a table scene is */
            test_vsc_place(1, 4);
            test_vsc_native_answer = fa;
            void *const made = vsc_zone_scene(test_vsc_zones[4]);
            assert(made && made != fa && made != s2 && vsc_scoped_other == 1 && vsc_lazy == lazy + 1 &&
                   vsc_lazy_none == none_before + 1);
            assert(!vsc_scene_of(test_vsc_zones[3]) && vsc_scoped_other == 2); /* nobody there: none */
            /* slot 1's scope number and no scope: X4's own answer, as before */
            for (unsigned k = 0; k < 2; k++) {
                pstk_scope_slot = k;
                test_vsc_native_answer = fa;
                assert(vsc_zone_scene(test_vsc_zones[0]) == fa && vsc_scene_of(test_vsc_zones[0]) == fa);
            }
            assert(vsc_scoped_home >= 3 && vsc_scoped_other == 2);
            /* view point 1 unreadable: X4's answer stays */
            pstk_scope_slot = 2;
            {
                const uint64_t id = view_ids[0], home = vsc_scoped_home;
                view_ids[0] = id + 1;
                test_vsc_native_answer = (void *)0x1234;
                assert(vsc_zone_scene(test_vsc_zones[0]) == (void *)0x1234 && vsc_scoped_home == home);
                view_ids[0] = id;
            }
            {
                char text[512];
                vsc_status(text, sizeof(text));
                assert(strstr(text, ",scoped:"));
            }
            /* the rows: one per kind and sector (the test's sectors all have ID 0) however often it was asked, read once */
            {
                static char rows[VSC_ASK_ROWS * 400];
                assert(vsc_ask_count == 2 && vsc_asks[0].home == 1 && !strcmp(vsc_asks[0].native, "none") &&
                       vsc_asks[1].home == 0 && !strcmp(vsc_asks[1].native, "A"));
                assert(vsc_ask_text(rows, sizeof(rows)) > 0 && strstr(rows, "VIEW_SCENE_ASK tick=") &&
                       strstr(rows, " slot=2 kind=home x4=none ") && strstr(rows, " kind=other x4=A ") &&
                       strstr(rows, " cue=- chain="));
                assert(!vsc_ask_text(rows, sizeof(rows)) && !rows[0]);
                assert(vsc_ask_text(rows, 64) == 0);
                vsc_ask_count = vsc_ask_read = 0;
            }
            pstk_scope_slot = saved_scope;
            pslots[2].player = saved_player;
            vsc_scoped_home = vsc_scoped_other = 0;
            test_vsc_native_answer = NULL;
            test_vsc_fresh(fa);
            test_vsc_world();
        }
        /* The frame stub, run: rsi = the FPC; rbx = its character's scene, A's global when it has none (or no scene). */
        {
            unsigned char *code =
                    VirtualAlloc(NULL, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            assert(code);
            unsigned char *const stub = code + 0x100, *const back = code + 0x200;
            static const unsigned char entry[] = {0x53, 0x56, 0x48, 0x89,
                                                  0xce, 0xe9}; /* push rbx; push rsi; mov rsi,rcx; jmp stub */
            static const unsigned char tail[] = {0x48, 0x89, 0xd8,
                                                 0x5e, 0x5b, 0xc3}; /* mov rax,rbx; pop rsi; pop rbx; ret */
            memcpy(code, entry, sizeof(entry));
            int32_t rel = (int32_t)(stub - (code + sizeof(entry) + 4));
            memcpy(code + sizeof(entry), &rel, 4);
            memcpy(back, tail, sizeof(tail));
            const unsigned n = vsc_fpc_frame_stub_bytes(stub, back);
            assert(n == 48u && n <= 0x80u);
            FlushInstructionCache(GetCurrentProcess(), code, 0x1000);
            void *(*run)(void *) = (void *(*)(void *))(void *)code;
            void *saved_a = NULL;
            memcpy(&saved_a, X4P(VSC_SCENE_A), 8);
            {
                void *g = (void *)0x6a6a6a00;
                memcpy(X4P(VSC_SCENE_A), &g, 8);
            }
            assert(run(fpc) == fa);
            {
                void *s = sb;
                memcpy(wrapper + 8, &s, 8);
            }
            assert(run(fpc) == sb);
            {
                void *s = NULL;
                memcpy(wrapper + 8, &s, 8);
            }
            assert(run(fpc) == (void *)0x6a6a6a00);
            {
                void *w = NULL;
                memcpy(fpc + 0x270, &w, 8);
            }
            assert(run(fpc) == (void *)0x6a6a6a00);
            memcpy(X4P(VSC_SCENE_A), &saved_a, 8);
            assert(VirtualFree(code, 0, MEM_RELEASE));
        }
        char text[512];
        vsc_status(text, sizeof(text));
        assert(strstr(text, ",pin:") && strstr(text, ",fpc:"));
        test_vsc_native_answer = NULL;
        InterlockedExchange(&vsc_active, 0);
        vsc_armed = 0;
    }
    vsc_anchor_latch = saved_latch;
    vsc_anchor_camera = vsc_anchor_home = 0;
    vsc_ctor_native = NULL;
    vsc_anchor_native = NULL;
    vsc_step_native = NULL;
    vsc_zone_native = NULL;
    vsc_highway_native = NULL;
    rid_allocate_native = NULL;
    memset(vsc_entries, 0, sizeof(vsc_entries));
    memset((void *)vsc_extra, 0, sizeof(vsc_extra));
    vsc_created = vsc_armed = vsc_installed = 0;
    vsc_active = 0;
    rc_failures = 0;
    vsc_steps = vsc_moves = vsc_rebases = vsc_assigns = vsc_releases = vsc_early = vsc_blocked_ticks =
            vsc_follows = vsc_pre = 0;
    vsc_blocked_now = 0;
    vsc_view_forget();
    memset(&vsc_a, 0, sizeof(vsc_a));
    vsc_pins = vsc_unpins = vsc_lazy = vsc_keeps = vsc_anchor_skips = 0;
    vsc_pins_latch = vsc_pins_ask = vsc_anchor_ask = 0;
    vsc_fpc_moved = vsc_fpc_inner = vsc_fpc_none = 0;
    memcpy(view_points, saved_points, sizeof(saved_points));
    memcpy(view_ids, saved_ids, sizeof(saved_ids));
    view_count = saved_count;
    rc_view_sector58 = saved_home;
    memcpy(X4P(VSC_SCENE_B), &saved_b, 8);
    printf("view scenes table/anchors/slot 943/steps/create/stop tests PASS\n");
}
/* The code the group calls and answers for, as read from the build: B's constructor call, the step, the vtable entries. */
static void test_view_scenes_native_image(unsigned char *mapped) {
    assert(*(uint64_t *)(X4B(mapped, VSC_ZONE_SLOT)) == 0x140000000ULL + x4_rva(VSC_ZONE) &&
           *(uint64_t *)(X4B(mapped, VSC_HIGHWAY_SLOT)) == 0x140000000ULL + x4_rva(VSC_HIGHWAY));
    /* 0x83f91e: mov dword [rsp+0x28], 0x10000; mov dword [rsp+0x20], 0x10000; mov r9d, 0x10000; lea rdx, name; mov rcx, rax; call 0xba090. */
    assert(!memcmp(X4B(mapped, 0x83f901),
                   "\xc7\x44\x24\x28\x00\x00\x01\x00\xc7\x44\x24\x20\x00\x00\x01\x00\x41\xb9\x00\x00\x01\x00",
                   22));
    assert(X4B(mapped, 0x83f91e)[0] == 0xe8 &&
           X4REL(0x83f923u, *(int32_t *)(X4B(mapped, 0x83f91f))) == VSC_CTOR);
    /* "Cutscene", its size and capacity in the std::string the call gets. */
    assert(*(uint64_t *)(X4B(mapped, 0x83f8eb)) == 0x656e656373747543ULL &&
           *(uint32_t *)(X4B(mapped, 0x83f8dd)) == 15u && *(uint32_t *)(X4B(mapped, 0x83f8e5)) == 8u);
    /* A's and B's steps in UniverseFrameUpdate, both through 0xba600; B is the second. */
    assert(X4B(mapped, 0x9fe459)[0] == 0xe8 &&
           X4REL(0x9fe45eu, *(int32_t *)(X4B(mapped, 0x9fe45a))) == VSC_STEP &&
           X4B(mapped, 0x9fe48b)[0] == 0xe8 &&
           X4REL(0x9fe490u, *(int32_t *)(X4B(mapped, 0x9fe48c))) == VSC_STEP);
    assert(X4REL(0x9fe465u, *(int32_t *)(X4B(mapped, 0x9fe461))) == VSC_SCENE_B);
    /* The anchor call site: 0x97dff0 hands 0xbd410 the scene, a pointer to the zone and the rebase flag. */
    assert(X4B(mapped, 0x97e4f9)[0] == 0xe8 &&
           X4REL(0x97e4feu, *(int32_t *)(X4B(mapped, 0x97e4fa))) == VSC_ANCHOR);
    puts("view scenes constructor call, steps, vtable entries and anchor call verified");
}
