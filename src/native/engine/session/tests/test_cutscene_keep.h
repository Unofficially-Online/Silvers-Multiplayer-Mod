/* Synthetic memory checks for the opt-in cache and the gate's status line. */
static void test_cutscene_keep(void) {
    _Alignas(16) unsigned char word[16];
    uint64_t v = CKEEP_ORIGINAL;
    memcpy(word, &v, 8);
    memset(word + 8, 0xcc, 8);
    unsigned char *const page = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READ);
    assert(page);
    DWORD old;
    assert(VirtualProtect(page, 4096, PAGE_READWRITE, &old));
    memcpy(page + 16, word, 16);
    assert(VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old));
    assert(!ckeep_swap(NULL, CKEEP_ORIGINAL, CKEEP_PATCHED));
    assert(!ckeep_swap(page + 16, CKEEP_PATCHED, CKEEP_ORIGINAL));
    memcpy(&v, page + 16, 8);
    assert(v == CKEEP_ORIGINAL);
    assert(ckeep_swap(page + 16, CKEEP_ORIGINAL, CKEEP_PATCHED));
    memcpy(&v, page + 16, 8);
    assert(v == CKEEP_PATCHED);
    assert(!memcmp(page + 24, word + 8, 8));
    MEMORY_BASIC_INFORMATION info;
    assert(VirtualQuery(page, &info, sizeof(info)) && info.Protect == PAGE_EXECUTE_READ);
    assert(ckeep_swap(page + 16, CKEEP_PATCHED, CKEEP_ORIGINAL));
    memcpy(&v, page + 16, 8);
    assert(v == CKEEP_ORIGINAL);
    VirtualFree(page, 0, MEM_RELEASE);
    const int a = ckeep_armed, p = ckeep_patched;
    ckeep_armed = 1;
    ckeep_patched = 1;
    char out[64];
    assert(ckeep_status(out, sizeof(out)) > 0 && !strcmp(out, "cutscene_keep=1:1 why=-") &&
           !ckeep_status(out, 8));
    ckeep_armed = a;
    ckeep_patched = p;
    puts("cutscene keep: guarded install and restore, adjacent bytes, page protection and status PASS");
}

static unsigned char *test_pmath_map(const char *path);

/* A mapped copy of either supported image. All writes go to the copy. */
static void test_cutscene_keep_native_image(const char *path) {
    unsigned char *const m = test_pmath_map(path);
    const int saved_armed = ckeep_armed, saved_patched = ckeep_patched;
    const char *const saved_why = ckeep_why;
    assert(ckeep_pins(m));
    assert((x4_rva(CKEEP_SITE) & ~(size_t)15) == ((x4_rva(CKEEP_SITE) + 7) & ~(size_t)15));
    assert(CKEEP_AFTER + 5u == CKEEP_TARGET && x4_rva(CKEEP_AFTER) + 5 == x4_rva(CKEEP_TARGET));
    unsigned char *const b = X4B(m, CKEEP_AFTER) + 8;
    const unsigned char was = *b;
    *b ^= 1;
    ckeep_armed = 0;
    ckeep_patched = 0;
    assert(!ckeep_arm_at(m) && !strcmp(ckeep_why, "cutscene_keep_pins") && !ckeep_patched);
    uint64_t at = 0;
    unsigned char *const site = X4B(m, CKEEP_SITE);
    memcpy(&at, site, 8);
    assert(at == CKEEP_ORIGINAL);
    *b = was;
    unsigned char before[48], now[48];
    memcpy(before, site - 16, 48);
    ckeep_armed = 0;
    ckeep_patched = 0;
    ckeep_why = "-";
    assert(ckeep_arm_at(m) && ckeep_armed && ckeep_patched && !strcmp(ckeep_why, "-"));
    int32_t rel = 0;
    memcpy(&at, site, 8);
    memcpy(&rel, site + 1, 4);
    assert(at == CKEEP_PATCHED && site[0] == 0xe9 && X4REL(CKEEP_SITE + 5u, rel) == CKEEP_TARGET);
    assert(site + 5 + rel == X4B(m, CKEEP_TARGET));
    memcpy(now, site - 16, 48);
    assert(!memcmp(now, before, 16) && !memcmp(now + 24, before + 24, 24));
    assert(ckeep_pins(m) && ckeep_arm_at(m));
    ckeep_armed = 0;
    assert(ckeep_arm_at(m) && ckeep_patched);
    ckeep_armed = saved_armed;
    ckeep_patched = saved_patched;
    ckeep_why = saved_why;
    VirtualFree(m, 0, MEM_RELEASE);
    puts("cutscene keep native image: pins, refusal, landing, adjacent bytes and repeated activation PASS");
}
