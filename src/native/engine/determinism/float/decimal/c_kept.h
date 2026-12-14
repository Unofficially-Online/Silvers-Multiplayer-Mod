/* Decimal, kept C part: the two readers X4 calls through the stubs (its calling convention, the fallback
 * value the fifth argument) and the table of the pinned reader entries that holds their addresses. Stays C
 * in both builds; the Rust module reads the table by its imports. */

/* ---- The readers: X4's calling convention, the fallback value is the fifth argument ---- */

static double pdec_read64(const char *text, void *unused1, void *unused2, void *unused3, double fallback) {
    (void)unused1;
    (void)unused2;
    (void)unused3;
    return x4pd_parse64(text, ';', NULL, NULL, fallback);
}
static float pdec_read32(const char *text, void *unused1, void *unused2, void *unused3, float fallback) {
    (void)unused1;
    (void)unused2;
    (void)unused3;
    return x4pd_parse32(text, ';', NULL, NULL, fallback);
}

/* ---- Sites: the two pinned readers ---- */

typedef struct {
    unsigned rva, size;
    const char *sha;
    void *target;
} pdec_site;
static const pdec_site pdec_sites[PDEC_COUNT] = {
        {0x14c3090u, 0x4b4u, "2cdc7e8eb8fe0a5de5594a3ef478e1cf3381777a7d3ac0adf7beba54e12ec944",
         (void *)pdec_read64},
        {0x14c2bd0u, 0x4b8u, "dad25ab672216a403a8d765e4fb2f5875121939000480425c7dafa402f732af6",
         (void *)pdec_read32},
};
