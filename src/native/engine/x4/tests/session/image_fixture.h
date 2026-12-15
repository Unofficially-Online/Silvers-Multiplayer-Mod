/* A fabricated PE with read-only code and data, writable data, and a discarded relocation section. */
static void test_imr_section(unsigned char *base, unsigned i, const char *name, uint32_t rva, uint32_t size,
                             uint32_t flags) {
    unsigned char *s = base + 0x80 + 24 + 0xf0 + 40 * i;
    memset(s, 0, 40);
    memcpy(s, name, strlen(name));
    memcpy(s + 8, &size, 4);
    memcpy(s + 12, &rva, 4);
    memcpy(s + 36, &flags, 4);
}
static unsigned char *test_imr_new(void) {
    unsigned char *base = VirtualAlloc(NULL, 0x8000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    assert(base);
    base[0] = 'M';
    base[1] = 'Z';
    const uint32_t pe = 0x80;
    memcpy(base + 0x3c, &pe, 4);
    memcpy(base + pe, "PE\0\0", 4);
    const uint16_t sections = 4, optional = 0xf0;
    memcpy(base + pe + 6, &sections, 2);
    memcpy(base + pe + 20, &optional, 2);
    test_imr_section(base, 0, ".text", 0x1000, 0x2000, 0x60000020u);
    test_imr_section(base, 1, ".rdata", 0x3000, 0x1008, 0x40000040u);   /* a partial last block */
    test_imr_section(base, 2, ".data", 0x5000, 0x1000, 0xc0000040u);    /* writable: never compared */
    test_imr_section(base, 3, ".reloc", 0x6000, 0x1000, 0x42000040u);
    for (unsigned k = 0x1000; k < 0x7000; k++) {
        base[k] = (unsigned char)(k * 7u + 3u);
    }
    return base;
}
static void test_imr_changes(unsigned char *base) {
    /* Include a boundary crossing and the last partial block of a section. */
    base[0x110b] = 0xe8;
    {
        const int32_t rel = -0x2d0c40;
        memcpy(base + 0x110c, &rel, 4);
    }
    base[0x1235] ^= 0x5a;
    base[0x1236] ^= 0x11;
    base[0x1237] = 0xff;
    {
        static const unsigned char jmp[5] = {0xe9, 0x3b, 0xeb, 0x1e, 0xff};
        memcpy(base + 0x1400, jmp, 5);
    }
    base[0x150c] = 0xeb;
    base[0x150d] = 0x12;
    {
        const uint32_t flag = 0xff338dd3u;
        memcpy(base + 0x1609, &flag, 4);
    }
    const uint64_t slot = 0x1122334455667788ull;
    memcpy(base + 0x3108, &slot, 8);
    memcpy(base + 0x3128, &slot, 8);
    memset(base + 0x1ffc, 0xe9, 8);
    base[0x4007] ^= 1;
    base[0x5010] ^= 1;
    base[0x6010] ^= 1;   /* X4's own data and the loader's table: not ours to put back */
}
