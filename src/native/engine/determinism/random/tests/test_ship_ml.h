/* native_gate_actor_rng_ml (determinism/random/ship.h ship_ml_*): medium and large ships' Move. A fixture actor runs as X4's, every
 * other ship in an admitted frame on the simulation thread enters the all-ship scope, and outside (not armed, the all-ship
 * RNG off, boot frames, another thread) X4's Move runs alone; the entries' owned check and the arming's refusals. */
static unsigned test_sml_calls, test_sml_scoped;
static void *test_sml_self;
static void test_sml_original(void *self) {
    test_sml_self = self;
    ++test_sml_calls;
}
static void test_sml_scope(ship_fn original, void *self) {
    ++test_sml_scoped;
    original(self);
}
static DWORD WINAPI test_sml_foreign(LPVOID self) {
    ship_ml_move(self);
    return 0;
}
static void test_ship_ml(void) {
    const uint64_t saved_issued = stats.issued;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    const int saved_phase = boot_phase, saved_boot = boot_mode, saved_installed = ship_ml_installed;
    const LONG saved_all = actor_all_armed;
    void *saved_component = actor_components[0];
    const uint64_t saved_id = actor_ids[0];
    static __attribute__((aligned(16))) unsigned char ship[0x40], fixture[0x40];
    const uint64_t fixture_id = 0x5151;
    memcpy(fixture + 8, &fixture_id, 8);
    actor_components[0] = fixture;
    actor_ids[0] = fixture_id;
    ship_ml_original_test = test_sml_original;
    ship_ml_scope_test = test_sml_scope;
    ship_ml_calls = ship_ml_keyed = ship_ml_fixture = ship_ml_native = 0;
    test_sml_calls = test_sml_scoped = 0;
    stats.active = 1;
    boot_phase = 3;
    stats.issued = 2312;
    ui_thread = GetCurrentThreadId();
    ship_ml_installed = 1;
    actor_all_armed = 1;
    /* An ordinary medium or large ship: the all-ship scope. */
    ship_ml_move(ship);
    assert(test_sml_calls == 1 && test_sml_scoped == 1 && test_sml_self == ship && ship_ml_keyed == 1);
    /* A fixture actor: X4's Move as before, no scope. */
    ship_ml_move(fixture);
    assert(test_sml_calls == 2 && test_sml_scoped == 1 && test_sml_self == fixture && ship_ml_fixture == 1);
    /* Outside: the all-ship RNG off, a boot frame, not armed, another thread: X4's Move alone. */
    actor_all_armed = 0;
    ship_ml_move(ship);
    actor_all_armed = 1;
    boot_phase = 2;
    ship_ml_move(ship);
    boot_phase = 3;
    ship_ml_installed = 0;
    ship_ml_move(ship);
    ship_ml_installed = 1;
    {
        HANDLE t = CreateThread(NULL, 0, test_sml_foreign, ship, 0, NULL);
        assert(t);
        WaitForSingleObject(t, 2000);
        CloseHandle(t);
    }
    assert(test_sml_calls == 6 && test_sml_scoped == 1 && ship_ml_native == 4 && ship_ml_calls == 6);
    {
        char out[256];
        assert(ship_ml_status(out, sizeof(out)) > 0 &&
               strstr(out, "calls=6 keyed=1 fixture=1 native=4 owned=1"));
    }
    /* Arming refuses after the first tick and without the all-ship RNG; nothing is swapped. */
    ship_ml_installed = 0;
    ship_ml_slots = 0;
    stats.issued = 1;
    assert(!ship_ml_arm() && !ship_ml_slots);
    stats.issued = 0;
    boot_mode = 1;
    boot_phase = 0;
    actor_all_armed = 0;
    assert(!ship_ml_arm() && !ship_ml_slots);
    assert(ship_ml_owned()); /* nothing held: owned */
    ship_ml_original_test = NULL;
    ship_ml_scope_test = NULL;
    ship_ml_calls = ship_ml_keyed = ship_ml_fixture = ship_ml_native = 0;
    actor_components[0] = saved_component;
    actor_ids[0] = saved_id;
    ship_ml_installed = saved_installed;
    actor_all_armed = saved_all;
    stats.issued = saved_issued;
    ui_thread = saved_ui;
    stats.active = saved_active;
    boot_phase = saved_phase;
    boot_mode = saved_boot;
    puts("medium and large ships: the all-ship scope for every ship but a fixture actor, X4's Move outside; arming refusals PASS");
}
/* Native image: both entries hold X4's Move 0x7cc810, the one the ship module's entries hold (and its hash pins), and the
 * classes are ShipMedium (vtable 0x2b82440) and ShipLarge (0x2b9bff8): the entries are their slot 674. */
static void test_ship_ml_image(const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file);
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt;
    assert(fread(&dos, 1, sizeof(dos), file) == sizeof(dos) && !fseek(file, dos.e_lfanew, SEEK_SET) &&
           fread(&nt, 1, sizeof(nt), file) == sizeof(nt));
    unsigned char *prior = image;
    image = VirtualAlloc(NULL, nt.OptionalHeader.SizeOfImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    assert(image);
    for (unsigned i = 0; i < nt.FileHeader.NumberOfSections; i++) {
        IMAGE_SECTION_HEADER section;
        assert(fread(&section, 1, sizeof(section), file) == sizeof(section));
        long next = ftell(file);
        if (section.SizeOfRawData) {
            assert(!fseek(file, section.PointerToRawData, SEEK_SET));
            assert(fread((image + section.VirtualAddress), 1, section.SizeOfRawData, file) ==
                   section.SizeOfRawData);
        }
        assert(!fseek(file, next, SEEK_SET));
    }
    fclose(file);
    const uint64_t move =
            0x140000000ull + x4_rva(SHIP_MOVE); /* relocated absolute addresses at the preferred base */
    assert(*(uint64_t *)(X4P(SHIP_M_ENTRY)) == move && *(uint64_t *)(X4P(SHIP_L_ENTRY)) == move);
    assert(*(uint64_t *)(X4P(SHIP_ENTRY)) == move && *(uint64_t *)(X4P(SHIP_XL_ENTRY)) == move);
    assert(SHIP_M_ENTRY == 0x2b82440u + 674u * 8u && SHIP_L_ENTRY == 0x2b9bff8u + 674u * 8u &&
           SHIP_ENTRY == 0x2b7feb8u + 674u * 8u);
    assert(hash_ok(X4P(SHIP_MOVE), 1503, "a0346a6203409b640354b5bef3df9521b06d53da40fd23a1c701e562a863ec8b"));
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("medium and large ships: native entries hold the ship Move verified");
}
