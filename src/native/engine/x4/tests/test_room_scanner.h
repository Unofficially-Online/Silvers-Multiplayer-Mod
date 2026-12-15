/* A source tree containing two running scanners, one stopped scanner and one unrelated source. */
#define TPHR_CLASS 0x200u /* a test component: its class, one byte */
#define TPHR_HIDDEN 0x201u /* a test room: X4's visibility says no */
static unsigned char tphr_is_class(void *component, int klass) {
    return ((unsigned char *)component)[TPHR_CLASS] == (unsigned char)klass;
}
typedef struct {
    int32_t type, pad;
    unsigned char **from, **to, **capacity;
    uint64_t spare;
} tphr_entry;
typedef struct {
    tphr_entry *begin, *end, *capacity;
} tphr_table;
static tphr_entry tphr_entries[8];
static tphr_table tphr_tables[8];
static unsigned char *tphr_lists[8][4];
static unsigned char *tphr_rooms_of[8][4]; /* the collect's answer per room index */
static unsigned tphr_counts[8], tphr_adds, tphr_removes, tphr_frees, tphr_allocs;
static unsigned char (*tphr_room)[0x300];
static int tphr_index(const unsigned char *room) {
    for (int i = 0; i < 8; i++) {
        if (tphr_room[i] == room) {
            return i;
        }
    }
    return -1;
}
static void tphr_listen(unsigned char *room, unsigned char *scanner, int on) {
    const int i = tphr_index(room);
    unsigned char **l = tphr_lists[i];
    unsigned n = (unsigned)(tphr_entries[i].to - tphr_entries[i].from);
    if (on) {
        l[n++] = scanner;
    } else {
        for (unsigned j = 0; j < n; j++) {
            if (l[j] == scanner) {
                l[j] = l[--n];
                break;
            }
        }
    }
    tphr_entries[i].to = l + n;
}
static void tphr_added(void *listener, void *sender, double time, void *room) {
    (void)sender;
    (void)time;
    tphr_adds++;
    if (!((unsigned char *)room)[TPHR_HIDDEN]) {
        tphr_listen((unsigned char *)room, (unsigned char *)listener, 1);
    }
}
static void tphr_removed(void *listener, void *sender, double time, void *room) {
    (void)sender;
    (void)time;
    tphr_removes++;
    tphr_listen((unsigned char *)room, (unsigned char *)listener, 0);
}
static void tphr_collect(void *room, phr_vector *out, int flag) {
    const int i = tphr_index((unsigned char *)room);
    unsigned n = 0;
    assert(flag == 1 && i >= 0 && !out->begin);
    while (n < 4 && tphr_rooms_of[i][n]) {
        n++;
    }
    if (!n) {
        return;
    }
    out->begin = (void **)malloc(8u * 4u);
    out->end = out->begin + n;
    out->capacity = out->begin + 4;
    memcpy(out->begin, tphr_rooms_of[i], 8u * n);
    tphr_allocs++;
}
static void tphr_free(void *storage, size_t bytes) {
    assert(bytes == 32u);
    free(storage);
    tphr_frees++;
}
static void *tphr_lookup(uint64_t id) {
    for (int i = 0; i < 8; i++) {
        uint64_t own = 0;
        memcpy(&own, tphr_room[i] + PHZ_ID, 8);
        if (own == id && tphr_room[i][TPHR_CLASS]) {
            return tphr_room[i];
        }
    }
    return NULL;
}
typedef struct {
    unsigned char manager[0x100], p1[0x300], other[0x300], npc[0x300], station[0x300], node[0x60],
            scanners[3][0x60], stranger[0x60];
    unsigned char rooms[8][0x300];
    void *component_vt[0x11f0 / 8 + 1], *scanner_vt[8], *stranger_vt[8];
    unsigned char *sources[4];
} tphr_fixture;
#define TPHR_PUT(buffer, offset, value)                       \
    do {                                                      \
        void *v_ = (void *)(value);                           \
        memcpy((unsigned char *)(buffer) + (offset), &v_, 8); \
    } while (0)
static void tphr_setup_rooms(tphr_fixture *w) {
    memset(w->component_vt, 0, sizeof(w->component_vt));
    w->component_vt[PHZ_IS_CLASS / 8] = (void *)tphr_is_class;
    void *cvt = w->component_vt, *none = NULL;
    tphr_room = w->rooms;
    memset(w->rooms, 0, sizeof(w->rooms));
    memset(tphr_rooms_of, 0, sizeof(tphr_rooms_of));
    memcpy(w->station, &cvt, 8);
    w->station[TPHR_CLASS] = 0x4d;
    TPHR_PUT(w->station, PHZ_PARENT, none);
    for (unsigned i = 0; i < 8; i++) {
        memcpy(w->rooms[i], &cvt, 8);
        w->rooms[i][TPHR_CLASS] = i < 6 ? PHR_ROOM_CLASS : 0;
        TPHR_PUT(w->rooms[i], PHZ_PARENT, w->station);
        uint64_t id = 0x440000u + i;
        memcpy(w->rooms[i] + PHZ_ID, &id, 8);
        memset(&tphr_entries[i], 0, sizeof(tphr_entries[i]));
        tphr_entries[i].type = PHR_ENTERED;
        tphr_entries[i].from = tphr_entries[i].to = tphr_lists[i];
        tphr_tables[i].begin = &tphr_entries[i];
        tphr_tables[i].end = &tphr_entries[i] + 1;
        TPHR_PUT(w->rooms[i], PHR_LISTENERS, &tphr_tables[i]);
    }
    w->rooms[5][TPHR_HIDDEN] = 1;
    tphr_rooms_of[0][0] = w->rooms[0];
    tphr_rooms_of[1][0] = w->rooms[1];
    tphr_rooms_of[1][1] = w->rooms[2];
    tphr_rooms_of[4][0] = w->rooms[4];
    tphr_rooms_of[4][1] = w->rooms[5];
    memcpy(w->p1, &cvt, 8);
    w->p1[TPHR_CLASS] = 0x2e;
    TPHR_PUT(w->p1, PHZ_PARENT, w->rooms[1]);
    memcpy(w->other, &cvt, 8);
    w->other[TPHR_CLASS] = 0x2e;
    TPHR_PUT(w->other, PHZ_PARENT, w->rooms[1]);
    memcpy(w->npc, &cvt, 8);
    w->npc[TPHR_CLASS] = 0x2f;
    TPHR_PUT(w->npc, PHZ_PARENT, w->rooms[4]);
}

static void tphr_setup_manager(tphr_fixture *w) {
    void *svt = w->scanner_vt, *xvt = w->stranger_vt;
    memset(w->manager, 0, sizeof(w->manager));
    TPHR_PUT(w->manager, PHZ_MANAGER_PLAYER, w->p1);
    TPHR_PUT(w->manager, PHZ_MAP_HEADER + PHZ_NODE_LEFT, w->node);
    TPHR_PUT(w->manager, PHZ_MAP_FIRST, w->node);
    memset(w->node, 0, sizeof(w->node));
    TPHR_PUT(w->node, PHZ_NODE_PARENT, w->manager + PHZ_MAP_HEADER);
    w->sources[0] = w->scanners[0];
    w->sources[1] = w->scanners[1];
    w->sources[2] = w->stranger;
    w->sources[3] = w->scanners[2];
    TPHR_PUT(w->node, PHZ_NODE_BEGIN, &w->sources[0]);
    TPHR_PUT(w->node, PHZ_NODE_END, &w->sources[4]);
    for (unsigned i = 0; i < 3; i++) {
        memset(w->scanners[i], 0, sizeof(w->scanners[i]));
        memcpy(w->scanners[i], &svt, 8);
        w->scanners[i][PHR_STARTED] = i != 1;
    }
    memset(w->stranger, 0, sizeof(w->stranger));
    memcpy(w->stranger, &xvt, 8);
    w->stranger[PHR_STARTED] = 1;
}

/* Check all pinned methods, the scanner classes and their event IDs on the selected image. */
static void test_pilot_hud_rooms_image(const char *path) {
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
    static unsigned char bytes[0x400];
    for (unsigned i = 0; i < PHR_PIN_COUNT; i++) {
        assert(test_pnat_file_bytes(f, sections, count, phr_pin_table[i].rva, phr_pin_table[i].size, bytes) &&
               hash_ok(bytes, phr_pin_table[i].size, phr_pin_table[i].sha));
    }
    static const char *const names[PHR_VTABLES] = {".?AVNPCScanner@ICom@UI@@",
                                                   ".?AVBasicFirstPersonSource@ICom@UI@@",
                                                   ".?AVFirstPersonDetailSource@ICom@UI@@"};
    for (unsigned i = 0; i < PHR_VTABLES; i++) {
        uint64_t col_va = 0, v = 0;
        unsigned td = 0;
        char text[64];
        assert(test_pnat_file_raw(f, sections, count, x4_rva(phr_vtables[i]) - 8, 8, bytes));
        memcpy(&col_va, bytes, 8);
        assert(test_pnat_file_raw(f, sections, count, (unsigned)(col_va - 0x140000000ULL) + 12, 4, bytes));
        memcpy(&td, bytes, 4);
        assert(test_pnat_file_raw(f, sections, count, td + 16, sizeof(text), (unsigned char *)text));
        text[sizeof(text) - 1] = 0;
        assert(!strcmp(text, names[i]));
        assert(test_pnat_file_bytes(f, sections, count, phr_vtables[i] + 8u * PHR_ADDED_SLOT, 16, bytes));
        memcpy(&v, bytes, 8);
        assert(v == 0x140000000ULL + x4_rva(PHR_ON_ADDED));
        memcpy(&v, bytes + 8, 8);
        assert(v == 0x140000000ULL + x4_rva(PHR_ON_REMOVED));
        assert(test_pnat_file_bytes(f, sections, count, phr_vtables[i] + 8u * PHR_START_SLOT, 8, bytes));
        memcpy(&v, bytes, 8);
        assert(v == 0x140000000ULL + x4_rva(PHR_START));
    }
    {
        static const struct {
            unsigned fn;
            unsigned id;
        } ids[] = {{0x975400u, 0x167}, {0x975410u, 0x168}, {0x974610u, PHR_ENTERED}};
        for (unsigned i = 0; i < 3; i++) {
            const unsigned char ret[6] = {
                    0xb8, (unsigned char)ids[i].id, (unsigned char)(ids[i].id >> 8), 0, 0, 0xc3};
            assert(test_pnat_file_bytes(f, sections, count, ids[i].fn, 6, bytes) && !memcmp(bytes, ret, 6));
        }
    }
    fclose(f);
}
