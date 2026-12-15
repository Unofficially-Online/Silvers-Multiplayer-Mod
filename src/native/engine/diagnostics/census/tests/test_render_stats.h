/* X4's render and effect statistics, read only (diagnostics/census/render_stats.h): the answer's text and the pins of this build. */
static void test_render_stats(void) {
    char out[RSTATS_WORDS * 9u + 1u];
    const uint32_t words[] = {0, 1, 0x1f, 0xffffffffu, 0x80000000u, 0x00abcdefu};
    assert(rstats_format(words, 6, out, sizeof(out)) == 31 &&
           !strcmp(out, "0,1,1f,ffffffff,80000000,abcdef"));
    assert(rstats_format(words, 1, out, sizeof(out)) == 1 && !strcmp(out, "0"));
    /* every word of the block at its widest still fits the answer's buffer; one byte short refuses */
    uint32_t full[RSTATS_WORDS];
    for (unsigned i = 0; i < RSTATS_WORDS; i++) {
        full[i] = 0xffffffffu;
    }
    assert(rstats_format(full, RSTATS_WORDS, out, sizeof(out)) == (int)(RSTATS_WORDS * 9u - 1u));
    assert(!rstats_format(full, RSTATS_WORDS, out, RSTATS_WORDS * 9u - 1u));
    assert(!rstats_format(words, 2, out, 3) && rstats_format(words, 2, out, 4) == 3 && !strcmp(out, "0,1"));
    /* A short output keeps preceding whole words. It never writes a dangling comma or a partial word. */
    memset(out, '!', sizeof(out));
    assert(!rstats_format(words, 2, out, 0) && out[0] == '!');
    assert(!rstats_format(words, 3, out, 5) && !memcmp(out, "0,1!!!", 6));
    assert(!rstats_format(words, 0, out, 1) && out[0] == 0);
    assert(!rstats_pins(NULL));
    /* the block: from 0x6adfc68, the zeroed part (0x290 bytes from 0x6adfc6c) holds the last counter read */
    assert(RSTATS_BLOCK + 4u * (RSTATS_WORDS - 1u) == 0x6adfd90u &&
           RSTATS_BLOCK + 4u * (RSTATS_WORDS - 1u) < 0x6adfc6cu + 0x290u);
}
static void test_render_stats_native_image(const char *path) {
    unsigned char *prior = image;
    image = test_pmath_map(path);
    assert(rstats_pins(image));
    const unsigned flips[] = {RSTATS_INIT + 2,    RSTATS_INIT + 9,       RSTATS_INIT + 12,     RSTATS_LOD_INC,
                              RSTATS_LOD_INC + 3, RSTATS_EFFECT_INC + 1, RSTATS_EFFECT_INC + 5};
    for (unsigned i = 0; i < sizeof(flips) / sizeof(flips[0]); i++) {
        X4P(flips[i])[0] ^= 1;
        assert(!rstats_pins(image));
        X4P(flips[i])[0] ^= 1;
    }
    assert(rstats_pins(image));
    /* the counters the test names are increments (inc dword [rip+x]) of the block's words in this build */
    const struct {
        unsigned site, word;
    } incs[] = {{0x751785u, 0xc70u}, {0xd72425u, 0xd2cu}, {0x383019u, 0xcc0u},
                {0xeeba86u, 0xd58u}, {0xd73e77u, 0xd80u}, {0xd71814u, 0xd84u}};
    for (unsigned i = 0; i < sizeof(incs) / sizeof(incs[0]); i++) {
        assert(!memcmp(X4P(incs[i].site), rstats_inc_pin, 2) &&
               rstats_target(image, incs[i].site, 6u) == (int)(0x6adf000u + incs[i].word));
    }
    VirtualFree(image, 0, MEM_RELEASE);
    image = prior;
}
