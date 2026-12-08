/* No turret weapon-mode update before the first admitted step (determinism/random/turret_boot.h): skipped during the load and the
 * boot frames (boot phase below 3, or no step issued yet), X4's update with its arguments in every admitted step, foreign=
 * for a call off the simulation thread, nothing skipped with the module off or the session inactive; the site by CAS, the
 * trampoline, the tick check, X4's call back, a site that is not X4's call refused; the status. */
static unsigned ttboot_calls;
static void *ttboot_manager, *ttboot_turret;
static void ttboot_original(void *manager, void *turret) {
    ++ttboot_calls;
    ttboot_manager = manager;
    ttboot_turret = turret;
}
static void test_turret_boot(void) {
    const int saved_active = stats.active, saved_mode = boot_mode, saved_phase = boot_phase;
    const uint64_t saved_issued = stats.issued;
    const DWORD saved_ui = ui_thread;
    unsigned char manager[0x100], turret[0x400];
    tboot_original_test = ttboot_original;
    tboot_installed = 1;
    tboot_calls = tboot_run = tboot_skipped = tboot_foreign = 0;
    ttboot_calls = 0;
    stats.active = 1;
    ui_thread = GetCurrentThreadId();
    /* the load and the boot frames: skipped, the turret's next time untouched */
    boot_phase = 1;
    stats.issued = 0;
    tboot_update(manager, turret);
    boot_phase = 2;
    tboot_update(manager, turret);
    boot_phase = 3;
    stats.issued = 0;
    tboot_update(manager, turret); /* phase 3, no step issued yet */
    assert(!ttboot_calls && tboot_skipped == 3 && tboot_calls == 3 && !tboot_run);
    /* a hot joiner's load: steps issued, phase not 3 */
    boot_phase = 2;
    stats.issued = 6000;
    tboot_update(manager, turret);
    assert(!ttboot_calls && tboot_skipped == 4);
    /* admitted steps: X4's update with its arguments */
    boot_phase = 3;
    stats.issued = 1;
    tboot_update(manager, turret);
    assert(ttboot_calls == 1 && ttboot_manager == manager && ttboot_turret == turret && tboot_run == 1 &&
           !tboot_foreign);
    stats.issued = 2400;
    tboot_update(manager, NULL);
    assert(ttboot_calls == 2 && !ttboot_turret && tboot_run == 2);
    /* off the simulation thread in an admitted step: X4's, counted foreign */
    ui_thread = GetCurrentThreadId() + 1;
    tboot_update(manager, turret);
    assert(ttboot_calls == 3 && tboot_foreign == 1 && tboot_run == 2);
    ui_thread = GetCurrentThreadId();
    /* the session inactive or the module off: X4's update, whatever the phase */
    stats.active = 0;
    boot_phase = 1;
    stats.issued = 0;
    tboot_update(manager, turret);
    assert(ttboot_calls == 4 && tboot_skipped == 4);
    stats.active = 1;
    tboot_installed = 0;
    tboot_update(manager, turret);
    assert(ttboot_calls == 5 && tboot_skipped == 4);
    {
        char status[256];
        assert(tboot_status(status, sizeof(status)) > 0);
        assert(strstr(status, "installed=0 calls=9 run=4 skipped=4 foreign=1 why=- check=-"));
    }
    /* the site on a region of the image's shape: ours by CAS, the trampoline (jmp to the rule), the tick check, X4's call
     * back; the pins; a site that is not X4's call: refused, nothing written */
    {
        unsigned char *const block = VirtualAlloc(NULL, 0x1000000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        assert(block);
        unsigned char *const region = block - 0x400000u, *const saved_image = image,
                             *const saved_page = tboot_page;
        image = region;
        tboot_page = NULL;
        tboot_installed = 0;
        tboot_why = "-";
        tboot_check_why = "-";
        unsigned char o[5];
        tboot_original(o);
        memcpy(region + TBOOT_SITE, o, 5);
        memcpy(region + TBOOT_HEAD, tboot_head, 10);
        assert(tboot_pins());
        region[TBOOT_HEAD + 3] ^= 1;
        assert(!tboot_pins() && pin_failed_rva == TBOOT_HEAD);
        region[TBOOT_HEAD + 3] ^= 1;
        assert(tboot_install() && tboot_installed && tboot_check());
        int32_t rel;
        memcpy(&rel, region + TBOOT_SITE + 1, 4);
        unsigned char *const t = region + TBOOT_SITE + 5 + rel;
        assert(region[TBOOT_SITE] == 0xe8 && t == tboot_page);
        static const unsigned char head[6] = {0xff, 0x25, 0, 0, 0, 0};
        void *to = NULL;
        assert(!memcmp(t, head, 6));
        memcpy(&to, t + 6, 8);
        assert(to == (void *)tboot_update);
        assert(!tboot_pins()); /* the site is ours now, not X4's call */
        region[TBOOT_SITE + 2] ^= 1;
        assert(!tboot_check() && !strcmp(tboot_check_why, "site_lost"));
        region[TBOOT_SITE + 2] ^= 1;
        tboot_check_why = "-";
        assert(tboot_check());
        tboot_uninstall();
        assert(!tboot_installed && !memcmp(region + TBOOT_SITE, o, 5) && !strcmp(tboot_why, "-"));
        region[TBOOT_SITE] = 0xcc;
        assert(!tboot_install() && !tboot_installed && !strcmp(tboot_why, "site") &&
               region[TBOOT_SITE] == 0xcc);
        VirtualFree(tboot_page, 0, MEM_RELEASE);
        tboot_page = saved_page;
        image = saved_image;
        VirtualFree(block, 0, MEM_RELEASE);
    }
    /* the arming: late after the load or the first step, or off the UI thread */
    tboot_why = "-";
    boot_mode = 1;
    boot_phase = 2;
    stats.issued = 0;
    assert(!tboot_arm() && !strcmp(tboot_why, "late"));
    boot_phase = 0;
    stats.issued = 1;
    assert(!tboot_arm());
    stats.issued = 0;
    ui_thread = GetCurrentThreadId() + 1;
    assert(!tboot_arm());
    ui_thread = GetCurrentThreadId();
    tboot_installed = 0;
    tboot_why = "-";
    tboot_check_why = "-";
    tboot_original_test = NULL;
    tboot_calls = tboot_run = tboot_skipped = tboot_foreign = 0;
    stats.active = saved_active;
    boot_mode = saved_mode;
    boot_phase = saved_phase;
    stats.issued = saved_issued;
    ui_thread = saved_ui;
    puts("turret boot tests PASS");
}
/* X4.exe: the site is X4's call of the weapon-mode update, after mov rcx,[rbx+0x6b0]; mov rdx,rdi; the update's draw of the
 * next time at 0x4ef3ef (FloatState on TLS+0x318) and its store to +0x360 at 0x4ef40a. */
static void test_turret_boot_image(const char *path) {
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
    unsigned char bytes[0x40];
    assert(test_pnat_file_bytes(f, sections, count, TBOOT_HEAD, 15u, bytes) &&
           !memcmp(bytes, tboot_head, 10));
    // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
    {int32_t r;memcpy(&r,bytes+11,4);assert(bytes[10]==0xe8 && X4REL((unsigned)(TBOOT_SITE+5),r)==TBOOT_UPDATE);}
    /* the update: mov r14d,0x318 (the thread's word), the FloatState call, the store of the next time to +0x360 */
    assert(test_pnat_file_bytes(f,sections,count,0x4ef3dbu,0x37u,bytes));
    {static const unsigned char word[6]={0x41,0xbe,0x18,0x03,0x00,0x00},store[8]={0xf2,0x0f,0x11,0x8f,0x60,0x03,0x00,0x00};
     assert(!memcmp(bytes,word,6) && bytes[0x4ef3efu-0x4ef3dbu]==0xe8 && !memcmp(bytes+(0x4ef40au-0x4ef3dbu),store,8));}
    // clang-format on
    fclose(f);
    puts("turret boot image tests PASS");
}
