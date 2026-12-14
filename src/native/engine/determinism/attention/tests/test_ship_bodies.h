/* Ships have physics bodies near every player (determinism/attention/ship_bodies.h): the rule answers yes for a ship that is a view
 * point's other than view point 1's or within 250 km of one (slots 2, 3 and 8 in turn), no beyond, for view point 1
 * alone, a stale view point, no game time, the module off or view points not in 'players' mode; the stubs' bytes and
 * their targets; the two sites by CAS, the tick check, a site that is not X4's. */
static double tsbody_time = 123.5;
static float tsbody_at[3]; /* where the fake GetTransformRelativeTo puts every view point from the ship */
static unsigned tsbody_gtr_calls;
static void *tsbody_gtr_space;
static double tsbody_gtr_time;
static double *tsbody_now(void) {
    return &tsbody_time;
}
static double *tsbody_no_now(void) {
    return NULL;
}
static void tsbody_gtr(void *component, float *inout, double time, void *space, unsigned char flag) {
    (void)component;
    assert(!flag && inout[0] == 0 && inout[4] == 1 && inout[9] == 1 && inout[14] == 1);
    tsbody_gtr_calls++;
    tsbody_gtr_space = space;
    tsbody_gtr_time = time;
    memcpy(inout, tsbody_at, sizeof(tsbody_at));
}
static void test_ship_bodies(void) {
    static unsigned char points[9][0x40], ship[0x40];
    static const float range = 6.25e10f, rows[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    void *saved_points[VIEW_MAX];
    uint64_t saved_ids[VIEW_MAX];
    memcpy(saved_points, view_points, sizeof(saved_points));
    memcpy(saved_ids, view_ids, sizeof(saved_ids));
    const unsigned saved_count = view_count;
    const int saved_mode = view_mode;
    const LONG saved_active = view_active;
    for (unsigned k = 1; k <= 8; k++) {
        uint64_t id = 0x51b00u + k;
        memset(points[k], 0, sizeof(points[k]));
        memcpy(points[k] + 8, &id, 8);
    }
    {
        uint64_t id = 0x51bffu;
        memset(ship, 0, sizeof(ship));
        memcpy(ship + 8, &id, 8);
    }
    sbody_fn.gtr = tsbody_gtr;
    sbody_fn.range = &range;
    sbody_fn.rows = rows;
    sbody_fn.now = tsbody_now;
    sbody_asks = sbody_near_count = sbody_self = sbody_no_time = 0;
    sbody_installed = 1;
    view_mode = VIEW_PLAYERS;
    InterlockedExchange(&view_active, 1);
    const unsigned slots[3] = {2, 3, 8};
    for (unsigned j = 0; j < 3; j++) {
        const unsigned k = slots[j];
        view_count = k;
        for (unsigned i = 0; i < k; i++) {
            view_points[i] = x4_component_from_pointer(points[i + 1]);
            memcpy(&view_ids[i], points[i + 1] + 8, 8);
        }
        /* slot k's own ship, every other player far: yes, without its own distance (the others' asked first) */
        tsbody_at[0] = 900000.0f;
        tsbody_at[1] = 0;
        tsbody_at[2] = 0;
        tsbody_gtr_calls = 0;
        assert(sbody_near(points[k]) == 1 && tsbody_gtr_calls == k - 2);
        /* 249.9 km from slot k (and from every other player): yes, asked from the ship at the thread's game time */
        tsbody_at[0] = 249900.0f;
        tsbody_at[1] = 0;
        tsbody_at[2] = 0;
        tsbody_gtr_calls = 0;
        assert(sbody_near(ship) == 1 && tsbody_gtr_calls == 1 && tsbody_gtr_space == ship &&
               tsbody_gtr_time == 123.5);
        /* 244 km on X4's own sum of three axes: yes; 250.1 km: no, after every player */
        tsbody_at[0] = 0;
        tsbody_at[1] = 140000.0f;
        tsbody_at[2] = 200000.0f;
        tsbody_gtr_calls = 0;
        assert(sbody_near(ship) == 1);
        tsbody_at[0] = 250100.0f;
        tsbody_at[1] = 0;
        tsbody_at[2] = 0;
        tsbody_gtr_calls = 0;
        assert(sbody_near(ship) == 0 && tsbody_gtr_calls == k - 1);
        /* view point 1 (X4's own player, which X4 has just asked about) is never asked: its ship alone is no */
        assert(sbody_near(points[1]) == 0);
        /* a view point whose object changed (stale latch): skipped */
        {
            uint64_t other = 0x51beeu;
            memcpy(points[k] + 8, &other, 8);
            assert(sbody_near(points[k]) == 0);
            memcpy(points[k] + 8, &view_ids[k - 1], 8);
        }
    }
    /* no game time on the thread: no, counted */
    tsbody_at[0] = 10.0f;
    sbody_fn.now = tsbody_no_now;
    {
        const LONG64 n = sbody_no_time;
        assert(sbody_near(ship) == 0 && sbody_no_time == n + 1);
    }
    sbody_fn.now = tsbody_now;
    /* off, view points not in 'players' mode or not active: X4's answer */
    sbody_installed = 0;
    assert(sbody_near(ship) == 0);
    sbody_installed = 1;
    view_mode = VIEW_OBSERVE;
    assert(sbody_near(ship) == 0);
    view_mode = VIEW_PLAYERS;
    InterlockedExchange(&view_active, 0);
    assert(sbody_near(ship) == 0);
    InterlockedExchange(&view_active, 1);
    view_count = 1;
    assert(sbody_near(ship) == 0); /* player 1 alone: nothing changes */
    {
        char row[200];
        assert(sbody_status(row, sizeof(row)) && !strncmp(row, "installed=1 asks=", 17));
    }
    /* the stubs: stub 1 runs X4's compare, jne to X4's second test, else the question; stub 2 takes the comiss's flags */
    {
        unsigned char *const base = VirtualAlloc(NULL, 0x800000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        assert(base);
        static unsigned char page[SBODY_PAGE];
        memset(page, 0xcc, sizeof(page));
        sbody_write_stubs(page, base);
#define TSBODY_ABS(at, target)                                                                           \
    do {                                                                                                 \
        void *to_;                                                                                       \
        assert(page[(at)] == 0xff && page[(at) + 1] == 0x25 && !memcmp(page + (at) + 2, "\0\0\0\0", 4)); \
        memcpy(&to_, page + (at) + 6, 8);                                                                \
        assert(to_ == (void *)(base + (target)));                                                        \
    } while (0)
        assert(!memcmp(page, "\x48\x3b\xdf\x75", 4));
        const unsigned ask = 5, goon = 5u + page[4];
        assert(!memcmp(page + ask, "\x48\x83\xec\x20\x48\x89\xf1\x48\xb8", 9));
        {
            void *rule;
            memcpy(&rule, page + ask + 9, 8);
            assert(rule == (void *)sbody_near);
        }
        assert(!memcmp(page + ask + 17, "\xff\xd0\x48\x83\xc4\x20\x84\xc0\x75\x0e", 10));
        TSBODY_ABS(ask + 27, SBODY_FALSE);
        TSBODY_ABS(ask + 41, SBODY_TRUE);
        assert(goon == ask + 55);
        TSBODY_ABS(goon, SBODY_ZONE_GOON);
        const unsigned away = SBODY_STUB_FAR;
        assert(page[away] == 0x77 && page[away + 1] == 14);
        TSBODY_ABS(away + 2, SBODY_TRUE);
        assert(!memcmp(page + away + 16, "\x48\x83\xec\x20\x48\x89\xf1\x48\xb8", 9));
        TSBODY_ABS(away + 16 + 27, SBODY_FALSE);
        TSBODY_ABS(away + 16 + 41, SBODY_TRUE);
#undef TSBODY_ABS
        VirtualFree(base, 0, MEM_RELEASE);
    }
    /* the sites: in, checked, lost, out; a site that is not X4's refuses */
    {
        unsigned char *const block = VirtualAlloc(NULL, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        assert(block);
        unsigned char *const region = block - 0x7d0000u;
        unsigned char *const saved_image = image;
        unsigned char *const saved_page = sbody_page;
        image = region;
        sbody_page = NULL;
        sbody_installed = 0;
        sbody_why = "-";
        sbody_check_why = "-";
        memcpy(region + SBODY_ZONE_SITE, sbody_zone_original, 9);
        memcpy(region + SBODY_FAR_SITE, sbody_far_original, 6);
        assert(sbody_install() && sbody_installed && sbody_page && sbody_check());
        {
            int32_t rel;
            memcpy(&rel, region + SBODY_ZONE_SITE + 1, 4);
            assert(region[SBODY_ZONE_SITE] == 0xe9 && region + SBODY_ZONE_SITE + 5 + rel == sbody_page);
            assert(!memcmp(region + SBODY_ZONE_SITE + 5, "\x0f\x1f\x40\x00", 4));
            memcpy(&rel, region + SBODY_FAR_SITE + 1, 4);
            assert(region[SBODY_FAR_SITE] == 0xe9 &&
                   region + SBODY_FAR_SITE + 5 + rel == sbody_page + SBODY_STUB_FAR);
            assert(region[SBODY_FAR_SITE + 5] == 0x90);
        }
        region[SBODY_FAR_SITE + 2] ^= 1;
        assert(!sbody_check() && !strcmp(sbody_check_why, "site_lost"));
        region[SBODY_FAR_SITE + 2] ^= 1;
        sbody_check_why = "-";
        assert(sbody_check());
        sbody_uninstall();
        assert(!sbody_installed && !memcmp(region + SBODY_ZONE_SITE, sbody_zone_original, 9) &&
               !memcmp(region + SBODY_FAR_SITE, sbody_far_original, 6));
        region[SBODY_FAR_SITE] = 0xcc;
        assert(!sbody_install() && !sbody_installed && !strcmp(sbody_why, "site"));
        assert(!memcmp(region + SBODY_ZONE_SITE, sbody_zone_original, 9)); /* the first site went back */
        VirtualFree(sbody_page, 0, MEM_RELEASE);
        sbody_page = saved_page;
        image = saved_image;
        VirtualFree(block, 0, MEM_RELEASE);
    }
    sbody_installed = 0;
    sbody_why = "-";
    sbody_check_why = "-";
    memset(&sbody_fn, 0, sizeof(sbody_fn));
    memcpy(view_points, saved_points, sizeof(saved_points));
    memcpy(view_ids, saved_ids, sizeof(saved_ids));
    view_count = saved_count;
    view_mode = saved_mode;
    InterlockedExchange(&view_active, saved_active);
    printf("ship bodies: a ship of or within 250 km of a player 2..N wants its bodies (slots 2, 3, 8), not beyond, not for player 1 alone, "
           "a stale view point, no game time, off; the stubs and their targets; the sites by CAS, the tick check, a foreign site PASS\n");
}
static void test_ship_bodies_image(const char *path) {
    FILE *f = fopen(path, "rb");
    assert(f);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    IMAGE_SECTION_HEADER sections[32];
    assert(fread(&dos, 1, sizeof(dos), f) == sizeof(dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
           !fseek(f, dos.e_lfanew, SEEK_SET));
    assert(fread(&nt, 1, sizeof(nt), f) == sizeof(nt) && x4_select_timestamp(nt.FileHeader.TimeDateStamp) &&
           nt.FileHeader.NumberOfSections <= 32);
    unsigned count = nt.FileHeader.NumberOfSections;
    assert(fread(sections, sizeof(*sections), count, f) == count);
    static unsigned char bytes[SBODY_FN_SIZE];
    assert(test_pnat_file_bytes(f, sections, count, SBODY_FN, SBODY_FN_SIZE, bytes) &&
           hash_ok(bytes, SBODY_FN_SIZE, SBODY_FN_SHA));
    /* the two sites as X4's, inside the pinned function; the answers no and yes; the second test's start */
    assert(!memcmp(bytes + (SBODY_ZONE_SITE - SBODY_FN), sbody_zone_original, 9) &&
           !memcmp(bytes + (SBODY_FAR_SITE - SBODY_FN), sbody_far_original, 6));
    assert(!memcmp(bytes + (SBODY_FALSE - SBODY_FN), "\x32\xc0", 2) &&
           !memcmp(bytes + (SBODY_TRUE - SBODY_FN), "\xb0\x01", 2));
    {
        int32_t rel;
        memcpy(&rel, bytes + (SBODY_ZONE_SITE - SBODY_FN) + 5, 4);
        assert(X4REL(SBODY_ZONE_SITE + 9u, rel) == SBODY_FALSE);
        memcpy(&rel, bytes + (SBODY_FAR_SITE - SBODY_FN) + 2, 4);
        assert(X4REL(SBODY_FAR_SITE + 6u, rel) == SBODY_FALSE);
    }
    assert(SBODY_FAR_SITE + 6u == SBODY_TRUE);
    /* the far test compares with the 250 km constant (comiss xmm2, [rip+...] right before the site) */
    {
        int32_t rel;
        memcpy(&rel, bytes + (SBODY_FAR_SITE - SBODY_FN) - 4, 4);
        assert(!memcmp(bytes + (SBODY_FAR_SITE - SBODY_FN) - 7, "\x0f\x2f\x15", 3) &&
               X4REL(SBODY_FAR_SITE, rel) == SBODY_RANGE);
    }
    assert(test_pnat_file_bytes(f, sections, count, SBODY_GTR, 0x40u, bytes) &&
           hash_ok(bytes, 0x40u, SBODY_GTR_SHA));
    assert(test_pnat_file_bytes(f, sections, count, SBODY_RANGE, 4u, bytes) &&
           hash_ok(bytes, 4u, SBODY_RANGE_SHA));
    {
        float range;
        memcpy(&range, bytes, 4);
        assert(range == 6.25e10f);
    }
    assert(test_pnat_file_bytes(f, sections, count, SBODY_TEMPLATE, 0x30u, bytes) &&
           hash_ok(bytes, 0x30u, SBODY_TEMPLATE_SHA));
    fclose(f);
    printf("ship bodies image: Ship slot 876 pinned, its two too-far exits, the answers, the 250 km constant, the PosRot rows PASS\n");
}
