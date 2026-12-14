/* A player 2..N's own mode tint (presentation/ui/mode_tint.h): on the mapped X4.exe the pinned action and transform, the layout
 * the action writes (the stores' targets read from its own rel32s), the travel colour written and X4's reset, and the
 * refusals (client 1's own player, an activity out of range, another thread). */
static int tmt_own = 2;
static int tmt_own_slot(void) {
    return tmt_own;
}
/* The 9.00 target of the rip-relative operand whose rel32 ends `size` bytes after `at` (the instruction's end). */
static unsigned tmt_target(unsigned at, unsigned size) {
    int32_t rel;
    memcpy(&rel, X4P(at + size - 4), 4);
    return X4REL(at + size, rel);
}
static void test_mode_tint_native_image(const char *path) {
    unsigned char *const prior = image, *const prior_base = pnat_base;
    const DWORD prior_ui = ui_thread;
    image = test_pmath_map(path);
    pnat_base = image;
    ui_thread = GetCurrentThreadId();
    mtint_checked = 0;
    mtint_ok = 0;
    mtint_own_slot_test = tmt_own_slot;
    mtint_sets = mtint_resets = mtint_refused = 0;
    assert(mtint_pins());
    const unsigned flips[] = {MTINT_ACTION + 0x40, MTINT_ACTION + 0x3c7, MTINT_TRANSFORM + 0x10,
                              MTINT_TRANSFORM + 0x2b0};
    for (unsigned i = 0; i < sizeof(flips) / sizeof(*flips); i++) {
        X4P(flips[i])[0] ^= 1;
        mtint_checked = 0;
        assert(!mtint_pins());
        X4P(flips[i])[0] ^= 1;
    }
    mtint_checked = 0;
    assert(mtint_pins());
    /* the action's stores: the colour, frequency, amplitude, end frequency, duration; its reset's; the HUD and the map */
    assert(tmt_target(0xc08f47u, 7) == MTINT_COLOUR && tmt_target(0xc08f4eu, 9) == MTINT_FREQUENCY &&
           tmt_target(0xc08f57u, 8) == MTINT_AMPLITUDE &&
           // clang-format off: tools/dev/x4_build_table.py reads the numbers near these bytes by line
           tmt_target(0xc08f5fu,9)==MTINT_END_FREQUENCY && tmt_target(0xc08f68u,8)==MTINT_DURATION);
    assert(tmt_target(0xc08bbbu,7)==MTINT_COLOUR && tmt_target(0xc08bdfu,8)==MTINT_DURATION);
    assert(tmt_target(0xc08bf4u,7)==MTINT_UI && tmt_target(0xc08e3cu,7)==MTINT_COLOURS && tmt_target(0xc08e43u,5)==MTINT_TRANSFORM);
    {static const unsigned char reset[]={0xff,0x90,0x48,0x03,0x00,0x00},set[]={0x41,0xff,0x92,0x40,0x03,0x00,0x00};
     assert(!memcmp(X4P(0xc08c11u),reset,sizeof(reset)) && !memcmp(X4P(0xc08e86u),set,sizeof(set)));}
    // clang-format on
    /* travel: orange_dark_glow (179, 97, 0), steady, no duration; no colour map and no HUD object in a mapped image */
    char look[256];
    assert(mtint_apply(1) && mtint_sets == 1 && mtint_look(look, sizeof(look)) > 0);
    assert(strstr(look, "tint=1 rgb=0.702/0.380/0.000 frequency=0.00 amplitude=0.00 duration=-1.00 ") &&
           strstr(look, " last=1 "));
    assert(mtint_apply(2) && mtint_look(look, sizeof(look)) > 0 &&
           strstr(look, "rgb=0.302/0.988/1.000 ")); /* cyan_bright_glow */
    assert(mtint_apply(3) && mtint_look(look, sizeof(look)) > 0 &&
           strstr(look, "rgb=0.702/0.000/0.702 ")); /* magenta_dark_glow */
    assert(mtint_apply(0) && mtint_resets == 1 && mtint_look(look, sizeof(look)) > 0 &&
           strstr(look, "tint=0 rgb=0.000/0.000/0.000 ") && strstr(look, " duration=-1.00 "));
    /* refused: client 1 (md/modes.xml tints player 1's), out of range, another thread */
    tmt_own = 1;
    assert(!mtint_apply(1) && mtint_refused == 1);
    tmt_own = 2;
    assert(!mtint_apply(4) && !mtint_apply(-1) && mtint_refused == 3);
    ui_thread = GetCurrentThreadId() + 1;
    assert(!mtint_apply(1) && mtint_refused == 4);
    ui_thread = GetCurrentThreadId();
    assert(mtint_look(look, sizeof(look)) > 0 && strstr(look, "tint=0 ") &&
           strstr(look, " own_tint=1/3/1/4 "));
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
    pnat_base = prior_base;
    ui_thread = prior_ui;
    mtint_checked = 0;
    mtint_ok = 0;
    mtint_own_slot_test = NULL;
    mtint_last = -1;
    mtint_why = "-";
    mtint_sets = mtint_resets = mtint_refused = 0;
    printf("mode tint: the pinned action's layout, a player 2..N's travel / scan colours and X4's reset on the image, the refusals; tests PASS\n");
}
