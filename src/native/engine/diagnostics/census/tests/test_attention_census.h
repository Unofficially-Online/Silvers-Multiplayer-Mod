/* native_gate_attention_census (synthetic): a registry of seven slots (a sector, two zones, three objects under them, one
 * object in no sector, a dead one, a slot that is not live): the counts by level, by class, by sector and by
 * sector x class, the rows and their order, the status, the arm's bounds. */
typedef struct {
    unsigned char bytes[0x200];
} test_acen_thing;
static void test_acen_make(test_acen_thing *t, uintptr_t vtable, uint64_t runtime, const void *parent,
                           uint32_t level, unsigned char life) {
    memset(t, 0, sizeof(*t));
    memcpy(t->bytes, &vtable, 8);
    memcpy(t->bytes + 8, &runtime, 8);
    memcpy(t->bytes + 0x70, &parent, 8);
    memcpy(t->bytes + 0x1ec, &level, 4);
    t->bytes[0xd3] = life;
}
static void test_attention_census(void) {
    static test_acen_thing things[9];
    static unsigned char reg[0x200], block[32 * 3];
    static const uintptr_t vt_sector = 0x7000, vt_zone = 0x7100, vt_ship = 0x7200, vt_other = 0x7300;
    assert(!acen_arm(29) && !acen_arm(100001) && !acen_arm(30.5) && !acen_run(1));
    assert(acen_arm(300) && acen_every == 300);
    test_acen_make(&things[0], vt_sector, 0x100, NULL, 5, 0); /* the sector */
    test_acen_make(&things[1], vt_zone, 0x101, &things[0], 8, 0); /* a zone with a view point */
    test_acen_make(&things[2], vt_zone, 0x102, &things[0], 6, 0); /* a zone out of reach */
    test_acen_make(&things[3], vt_ship, 0x103, &things[1], 9, 0); /* two ships in the first zone */
    test_acen_make(&things[4], vt_ship, 0x104, &things[1], 8, 0);
    test_acen_make(&things[5], vt_ship, 0x105, &things[2], 6, 0); /* one in the second */
    test_acen_make(&things[6], vt_other, 0x106, NULL, 1, 0); /* in no sector */
    test_acen_make(&things[7], vt_ship, 0x107, &things[1], 9, 2); /* dead: not counted */
    test_acen_make(&things[8], vt_ship, 0x108, &things[1], 9, 0); /* its slot is not live */
    memset(reg, 0, sizeof(reg));
    memset(block, 0, sizeof(block));
    uint32_t flags[3] = {0, 0, 0};
    for (unsigned i = 0; i < 9; i++) {
        void *p = &things[i];
        memcpy(block + (i / 3u) * 32u + 8u * (i % 3u), &p, 8);
        if (i != 8) {
            flags[i / 3u] |= 5u << (16u + 4u * (i % 3u));
        }
    }
    for (unsigned k = 0; k < 3; k++) {
        memcpy(block + k * 32u + 0x1c, &flags[k], 4);
    }
    void *b = block;
    memcpy(reg + ACEN_BLOCKS, &b, 8);
    acen_registry = reg;
    acen_block_slots = 9;
    acen_sector_vt = vt_sector;
    const uint64_t faults = acen_faults;
    assert(acen_run(600) && acen_tick == 600 && acen_total == 7 && acen_faults == faults);
    assert(acen_levels[1] == 1 && acen_levels[5] == 1 && acen_levels[6] == 2 && acen_levels[8] == 2 &&
           acen_levels[9] == 1 && !acen_levels[7]);
    assert(acen_class_count == 4 && acen_sector_count == 1 &&
           acen_pair_count ==
                   3); /* sector/sector, sector/zone, sector/ship; the one in no sector is below level 5 */
    char status[512], row[256];
    assert(acen_status(status, sizeof(status)) > 0 &&
           strstr(status,
                  "armed=1 every=300 at=600 runs=1 total=7 levels=0/1/0/0/0/1/2/0/2/1/0/0 classes=4 sectors=1 pairs=3"));
    /* Rows: classes by vtable, the sector, the pairs by vtable. The vtables are written relative to the image. */
    const uintptr_t base = (uintptr_t)image;
    char want[256];
    assert(acen_row(0, row, sizeof(row)) > 0);
    snprintf(want, sizeof(want), "kind=class vt=%llx levels=0/0/0/0/0/1/0/0/0/0/0/0",
             (unsigned long long)(vt_sector - base));
    assert(!strcmp(row, want));
    assert(acen_row(1, row, sizeof(row)) > 0);
    snprintf(want, sizeof(want), "kind=class vt=%llx levels=0/0/0/0/0/0/1/0/1/0/0/0",
             (unsigned long long)(vt_zone - base));
    assert(!strcmp(row, want));
    assert(acen_row(2, row, sizeof(row)) > 0);
    snprintf(want, sizeof(want), "kind=class vt=%llx levels=0/0/0/0/0/0/1/0/1/1/0/0",
             (unsigned long long)(vt_ship - base));
    assert(!strcmp(row, want));
    assert(acen_row(3, row, sizeof(row)) > 0 && strstr(row, "levels=0/1/0/0/0/0/0/0/0/0/0/0"));
    assert(acen_row(4, row, sizeof(row)) > 0 && !strncmp(row, "kind=sector id=", 15) &&
           strstr(row, " rt=100 levels=0/0/0/0/0/1/2/0/2/1/0/0"));
    assert(acen_row(5, row, sizeof(row)) > 0 && strstr(row, "kind=pair ") && strstr(row, " rt=100 ") &&
           strstr(row, " high=1/0/0/0/0/0/0"));
    assert(acen_row(6, row, sizeof(row)) > 0 && strstr(row, " rt=100 ") &&
           strstr(row, " high=0/1/0/1/0/0/0"));
    assert(acen_row(7, row, sizeof(row)) > 0 && strstr(row, " rt=100 ") &&
           strstr(row, " high=0/1/0/1/1/0/0"));
    assert(!acen_row(8, row, sizeof(row)) && !acen_row(5, row, 8));
    /* A second count starts from nothing: a level that changed moves, nothing is counted twice. */
    uint32_t seven = 7;
    memcpy(things[2].bytes + 0x1ec, &seven, 4);
    assert(acen_run(900) && acen_total == 7 && acen_levels[7] == 1 && acen_levels[6] == 1 && acen_runs == 2);
    /* An unreadable registry: no count, a fault. */
    acen_registry = NULL;
    acen_block_slots = 1u << 20;
    acen_sector_vt = 0;
    acen_every = 0;
    memset(acen_classes, 0, sizeof(acen_classes));
    memset(acen_sectors, 0, sizeof(acen_sectors));
    memset(acen_pairs, 0, sizeof(acen_pairs));
    acen_class_count = acen_sector_count = acen_pair_count = 0;
    acen_tick = UINT64_MAX;
    acen_runs = 0;
    acen_total = 0;
    printf("attention census tests PASS\n");
}
