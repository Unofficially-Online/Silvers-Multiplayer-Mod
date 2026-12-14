/* A docked ship with any player aboard stays on its pad (determinism/flight/dock_store.h): X4's "no" stays;
 * X4's "may" is refused for a ship with player 1, 2, 3 or 8 aboard (seated or on foot: its parents), for the
 * pad a slot on foot stands on, at the pad searches for the ship a player flew last; another ship, an empty
 * ship, a player elsewhere, observe and off: X4's answer; the nine sites by CAS, the trampolines, the tick
 * check, the pins, the status. Synthetic objects. */
static unsigned char tdks_answer;
static unsigned tdks_asked;
static unsigned char *tdks_players[PILOT_SLOTS + 1], *tdks_fpcs[PILOT_SLOTS + 1];
static unsigned char *tdks_player(unsigned k) {
    return tdks_players[k];
}
static unsigned char *tdks_fpc(unsigned k) {
    return tdks_fpcs[k];
}
static void *tdks_container, *tdks_ship;
static unsigned char tdks_flags[3];
static unsigned char tdks_may(void *container, void *ship, unsigned char a, unsigned char b,
                              unsigned char c) {
    ++tdks_asked;
    tdks_container = container;
    tdks_ship = ship;
    tdks_flags[0] = a;
    tdks_flags[1] = b;
    tdks_flags[2] = c;
    return tdks_answer;
}
static void test_dock_store(void) {
    static unsigned char station[0x100], bay[0x100], ship[0x100], other[0x100], room[0x100], bridge[0x100],
            area[0x100], fpc[0x400], player[PILOT_SLOTS + 1][DKS_PLAYER_LAST + 0x10];
#define TDKS_PUT(buffer, offset, value)                       \
    do {                                                      \
        void *v_ = (void *)(value);                           \
        memcpy((unsigned char *)(buffer) + (offset), &v_, 8); \
    } while (0)
#define TDKS_ID(buffer, offset, value)                        \
    do {                                                      \
        uint64_t v_ = (value);                                \
        memcpy((unsigned char *)(buffer) + (offset), &v_, 8); \
    } while (0)
    pslot_slot *const saved_slots = malloc(sizeof(pslots));
    assert(saved_slots);
    memcpy(saved_slots, pslots, sizeof(pslots));
    const uint64_t saved_issued = stats.issued;
    memset(pslots, 0, sizeof(pslots));
    TDKS_ID(bay, 8, 0x500);
    TDKS_PUT(bay, 0x70, station);
    TDKS_ID(ship, 8, 0x600);
    TDKS_PUT(ship, 0x70, bay);
    TDKS_ID(other, 8, 0x700);
    TDKS_PUT(other, 0x70, bay);
    TDKS_PUT(bridge, 0x70, ship);
    TDKS_PUT(room, 0x70, bridge);
    dks_may_test = tdks_may;
    dks_player_test = tdks_player;
    dks_fpc_test = tdks_fpc;
    dks_installed = 1;
    dks_observe = 0;
    for (unsigned k = 1; k <= PILOT_SLOTS; k++) {
        memset(player[k], 0, sizeof(player[k]));
        TDKS_PUT(player[k], 0x70, station);
        tdks_players[k] = player[k];
        tdks_fpcs[k] = NULL;
    }
    dks_calls = dks_allowed = 0;
    memset((void *)dks_refused, 0, sizeof(dks_refused));
    memset((void *)dks_slots, 0, sizeof(dks_slots));
    memset(&dks_first, 0, sizeof(dks_first));
    memset(&dks_last, 0, sizeof(dks_last));
    /* nobody aboard (every player on the station): X4's answer, its arguments; X4's no stays */
    tdks_answer = 1;
    assert(dks_rule_any(station, ship, 1, 2, 3) == 1 && tdks_asked == 1 && tdks_container == station &&
           tdks_ship == ship && tdks_flags[0] == 1 && tdks_flags[1] == 2 && tdks_flags[2] == 3);
    assert(dks_rule_pick(station, ship, 0, 0, 0) == 1);
    tdks_answer = 0;
    assert(!dks_rule_any(station, ship, 0, 0, 0) && dks_calls == 3 && dks_allowed == 2);
    tdks_answer = 1;
    const unsigned slots[4] = {1, 2, 3, 8};
    for (unsigned j = 0; j < 4; j++) {
        const unsigned k = slots[j];
        stats.issued = 100 + k;
        /* aboard: in the cockpit room, at the pilot's seat or on foot (the same parents) */
        TDKS_PUT(player[k], 0x70, room);
        assert(!dks_rule_any(station, ship, 0, 0, 0) && !dks_rule_pick(station, ship, 0, 0, 0) &&
               dks_slots[k] == 2 && dks_last.slot == k && dks_last.why == DKS_ABOARD &&
               dks_last.tick == 100 + k);
        assert(dks_rule_any(station, other, 0, 0, 0) == 1 && dks_rule_pick(station, other, 0, 0, 0) == 1);
        dks_observe = 1;
        assert(dks_rule_any(station, ship, 0, 0, 0) == 1 && dks_slots[k] == 3);
        dks_observe = 0;
        dks_installed = 0;
        assert(dks_rule_any(station, ship, 0, 0, 0) == 1 && dks_slots[k] == 3);
        dks_installed = 1;
        TDKS_PUT(player[k], 0x70, station);
        assert(dks_rule_any(station, ship, 0, 0, 0) == 1);
        /* the ship it flew last: at the pad searches only */
        TDKS_ID(player[k], DKS_PLAYER_LAST, 0x600);
        assert(dks_rule_any(station, ship, 0, 0, 0) == 1 && !dks_rule_pick(station, ship, 0, 0, 0) &&
               dks_last.why == DKS_LAST && dks_rule_pick(station, other, 0, 0, 0) == 1);
        TDKS_ID(player[k], DKS_PLAYER_LAST, 0);
        if (k == 1) {
            continue;
        }
        pslots[k].ship = ship;
        pslots[k].runtime = 0x600;
        assert(!dks_rule_pick(station, ship, 0, 0, 0) && dks_rule_any(station, ship, 0, 0, 0) == 1);
        pslots[k].ship = NULL;
        pslots[k].runtime = 0;
        assert(dks_rule_pick(station, ship, 0, 0, 0) == 1);
        /* on foot where the pad moves */
        tdks_fpcs[k] = fpc;
        TDKS_ID(fpc, DKS_FPC_AREA_ID, 0x500);
        TDKS_PUT(fpc, DKS_FPC_AREA, area);
        area[DKS_AREA_FLAGS] = 0x10;
        assert(!dks_rule_any(station, ship, 0, 0, 0) && dks_last.why == DKS_PAD && dks_last.slot == k);
        area[DKS_AREA_FLAGS] = 0x08;
        assert(dks_rule_any(station, ship, 0, 0, 0) == 1);
        area[DKS_AREA_FLAGS] = 0x10;
        TDKS_ID(fpc, DKS_FPC_AREA_ID, 0x501);
        assert(dks_rule_any(station, ship, 0, 0, 0) == 1);
        TDKS_ID(fpc, DKS_FPC_AREA_ID, 0x500);
        TDKS_PUT(fpc, DKS_FPC_AREA, NULL);
        assert(dks_rule_any(station, ship, 0, 0, 0) == 1);
        tdks_fpcs[k] = NULL;
    }
    /* parents in a ring end the walk; a missing player and no ship: X4's */
    TDKS_PUT(player[2], 0x70, player[2]);
    assert(dks_rule_any(station, ship, 0, 0, 0) == 1);
    tdks_players[2] = NULL;
    assert(dks_rule_any(station, ship, 0, 0, 0) == 1 && dks_rule_any(station, NULL, 0, 0, 0) == 1);
    {
        char status[512];
        assert(dks_status(status, sizeof(status)) > 0 && strstr(status, "installed=1 observe=0 ") &&
               strstr(status, " first=aboard:1@101 last=pad:8@108 why=- check=-"));
    }
    {
        unsigned char *const block = VirtualAlloc(NULL, 0x700000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        assert(block);
        unsigned char *const region = block - 0x1d0000u, *const saved_image = image,
                             *const saved_page = dks_page;
        image = region;
        dks_page = NULL;
        dks_installed = 0;
        dks_why = "-";
        dks_check_why = "-";
        for (unsigned i = 0; i < sizeof(dks_pins_at) / sizeof(*dks_pins_at); i++) {
            memcpy(region + dks_pins_at[i].rva, dks_pins_at[i].code, dks_pins_at[i].size);
        }
        for (unsigned i = 0; i < DKS_SITES; i++) {
            unsigned char o[5];
            dks_original(i, o);
            memcpy(region + dks_sites[i].rva, o, 5);
        }
        assert(dks_pins());
        for (unsigned i = 0; i < sizeof(dks_pins_at) / sizeof(*dks_pins_at); i++) {
            region[dks_pins_at[i].rva + 3] ^= 1;
            assert(!dks_pins() && pin_failed_rva == dks_pins_at[i].rva);
            region[dks_pins_at[i].rva + 3] ^= 1;
        }
        assert(dks_install() && dks_installed && dks_check() && !dks_pins());
        for (unsigned i = 0; i < DKS_SITES; i++) {
            int32_t rel;
            memcpy(&rel, region + dks_sites[i].rva + 1, 4);
            unsigned char *const t = region + dks_sites[i].rva + 5 + rel;
            void *to = NULL;
            static const unsigned char head[6] = {0xff, 0x25, 0, 0, 0, 0};
            assert(region[dks_sites[i].rva] == 0xe8 && !memcmp(t, head, 6));
            memcpy(&to, t + 6, 8);
            assert(to == (dks_sites[i].pick ? (void *)dks_rule_pick : (void *)dks_rule_any));
        }
        region[dks_sites[4].rva + 2] ^= 1;
        assert(!dks_check() && !strcmp(dks_check_why, "site_lost"));
        region[dks_sites[4].rva + 2] ^= 1;
        dks_check_why = "-";
        assert(dks_check());
        dks_uninstall();
        assert(!dks_installed && dks_pins() && !strcmp(dks_why, "-"));
        region[dks_sites[7].rva] = 0xcc;
        assert(!dks_install() && !dks_installed && !strcmp(dks_why, "site"));
        for (unsigned i = 0; i < DKS_SITES; i++) {
            if (i != 7) {
                unsigned char o[5];
                dks_original(i, o);
                assert(!memcmp(region + dks_sites[i].rva, o, 5));
            }
        }
        VirtualFree(dks_page, 0, MEM_RELEASE);
        dks_page = saved_page;
        image = saved_image;
        VirtualFree(block, 0, MEM_RELEASE);
    }
#undef TDKS_PUT
#undef TDKS_ID
    memcpy(pslots, saved_slots, sizeof(pslots));
    free(saved_slots);
    stats.issued = saved_issued;
    dks_installed = dks_observe = 0;
    dks_why = "-";
    dks_check_why = "-";
    dks_may_test = NULL;
    dks_player_test = dks_fpc_test = NULL;
    dks_calls = dks_allowed = 0;
    memset((void *)dks_refused, 0, sizeof(dks_refused));
    memset((void *)dks_slots, 0, sizeof(dks_slots));
    memset(&dks_first, 0, sizeof(dks_first));
    memset(&dks_last, 0, sizeof(dks_last));
    puts("dock store tests PASS");
}
/* X4.exe: the pins, the nine calls of 0x418250. */
static void test_dock_store_image(const char *path) {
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
    unsigned char bytes[0x40];
    assert(fread(sections, sizeof(*sections), count, f) == count);
    for (unsigned i = 0; i < sizeof(dks_pins_at) / sizeof(*dks_pins_at); i++) {
        assert(test_pnat_file_bytes(f, sections, count, dks_pins_at[i].rva, dks_pins_at[i].size, bytes) &&
               !memcmp(bytes, dks_pins_at[i].code, dks_pins_at[i].size));
    }
    for (unsigned i = 0; i < DKS_SITES; i++) {
        int32_t r;
        assert(test_pnat_file_bytes(f, sections, count, dks_sites[i].rva, 5u, bytes));
        memcpy(&r, bytes + 1, 4);
        assert(bytes[0] == 0xe8 && X4REL((unsigned)(dks_sites[i].rva + 5), r) == DKS_MAY);
    }
    fclose(f);
    puts("dock store image tests PASS");
}
