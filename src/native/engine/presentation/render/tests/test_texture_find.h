/* presentation/render/texture_find.h on X4.exe (a mapped copy): the stubs run on a table of this test's (the look with no place, with the
 * right one, with a stale one, past the count; the note), the pins' view, tamper, restore. */
typedef struct {
    uint64_t rbx, rcx, rbp, way;
} test_txf_result;
/* Where the stubs go on: the way's number in eax, back to the caller. */
__asm__(".text\n.p2align 4\ntest_txf_ways:\n"
        "movl $1,%eax\nret\n.p2align 4\nmovl $2,%eax\nret\n.p2align 4\nmovl $3,%eax\nret\n.p2align 4\nmovl $4,%eax\nret\n.p2align 4\n");
extern char test_txf_ways[];
static test_txf_result test_txf_call(const unsigned char *stub, void *owner, uint64_t hash, uint64_t place) {
    test_txf_result r;
    register void *r15 __asm__("r15") = owner;
    register const void *f __asm__("r11") = stub;
    uint64_t rdi = hash, rbx = place, rax, rcx, rbp;
    __asm__ volatile(
            "pushq %%rbp\n\tmovl $0x77,%%ebp\n\tcallq *%%r11\n\tmovq %%rbp,%%rdx\n\tpopq %%rbp\n\tmovq %%rdx,%2"
            : "=a"(rax), "=c"(rcx), "=r"(rbp), "+b"(rbx), "+D"(rdi), "+r"(f)
            : "r"(r15)
            : "rdx", "memory", "cc");
    r.rbx = rbx;
    r.rcx = rcx;
    r.rbp = rbp;
    r.way = rax;
    return r;
}
static void test_texture_find_native_image(const char *path) {
    unsigned char *prior = image;
    const DWORD saved_ui = ui_thread;
    const uint32_t saved_active = stats.active;
    image = test_pmath_map(path);
    unsigned char before[0x100], view[0x100];
    memcpy(before, X4P(TXF_LOOK) - 0x10, sizeof(before));
    stats.active = 0;
    ui_thread = GetCurrentThreadId();
    assert(!txf_arm() && !strcmp(txf_stage, "state"));
    stats.active = 1;
    {
        unsigned char *const spot[3] = {X4P(TXF_LOOK) + 20, X4P(TXF_HIT) + 2, X4P(TXF_NOTE) - 5};
        for (unsigned i = 0; i < 3; i++) {
            *spot[i] ^= 1;
            assert(!txf_arm() && !strcmp(txf_stage, "pins"));
            *spot[i] ^= 1;
        }
    }
    assert(txf_arm() && txf_installed && txf_intact && txf_arm());
    for (unsigned i = 0; i < 2; i++) {
        const unsigned char *at = X4P(txf_sites[i].rva);
        int32_t d;
        memcpy(&d, at + 1, 4);
        assert(at[0] == 0xe9 && at + 5 + d == txf_page + 0x80u * i);
    }
    assert(read_local(X4P(TXF_LOOK) - 0x10, view, sizeof(view)) && !memcmp(view, before, sizeof(view)));
    assert(txf_live->hit == X4P(TXF_HIT) && txf_live->loop == X4P(TXF_LOOP) &&
           txf_live->none == X4P(TXF_NONE) && txf_live->found == X4P(TXF_FOUND));
    void *const back[4] = {txf_live->hit, txf_live->loop, txf_live->none, txf_live->found};
    txf_live->hit = test_txf_ways;
    txf_live->loop = test_txf_ways + 16;
    txf_live->none = test_txf_ways + 32;
    txf_live->found = test_txf_ways + 48;
    unsigned char *owner = calloc(1, 0x104400), *table = calloc(64, 0x58);
    assert(owner && table);
    memcpy(owner + 0x104220, &table, 8);
    uint32_t count = 50;
    memcpy(owner + 0x104350, &count, 4);
    for (unsigned i = 0; i < 64; i++) {
        const uint64_t h = 0x9e3779b97f4a7c15ull * (i + 1u);
        memcpy(table + i * 0x58u + 0x10, &h, 8);
    }
    const uint64_t hash = 0x9e3779b97f4a7c15ull * 32u; /* entry 31 */
    test_txf_result r = test_txf_call(txf_page, owner, hash, 5);
    assert(r.way == 2 && (uint32_t)r.rbp == 50 && txf_live->misses == 1 &&
           !txf_live->hits); /* no place yet */
    r = test_txf_call(txf_page + 0x80, owner, hash, 31);
    assert(r.way == 4 && (uint32_t)r.rbx == 31 && txf_live->place[hash & 0xfff] == 31); /* found: noted */
    r = test_txf_call(txf_page, owner, hash, 5);
    assert(r.way == 1 && (uint32_t)r.rbx == 31 && r.rcx == (uint64_t)(uintptr_t)(table + 31u * 0x58u) &&
           (uint32_t)r.rbp == 50 && txf_live->hits == 1);
    r = test_txf_call(txf_page, owner, hash + 0x1000, 5);
    assert(r.way == 2 && txf_live->misses == 2); /* another hash at that place */
    const uint64_t moved = 1;
    memcpy(table + 31u * 0x58u + 0x10, &moved, 8);
    r = test_txf_call(txf_page, owner, hash, 5);
    assert(r.way == 2 && txf_live->misses == 3); /* the entry is another's now */
    memcpy(table + 31u * 0x58u + 0x10, &hash, 8);
    count = 31;
    memcpy(owner + 0x104350, &count, 4);
    r = test_txf_call(txf_page, owner, hash, 5);
    assert(r.way == 2 && (uint32_t)r.rbp == 31); /* past the count */
    count = 0;
    memcpy(owner + 0x104350, &count, 4);
    r = test_txf_call(txf_page, owner, hash, 5);
    assert(r.way == 2);
    r = test_txf_call(txf_page + 0x80, owner, hash, 0xffffff);
    assert(r.way == 3); /* X4's "none" stays */
    txf_live->hit = back[0];
    txf_live->loop = back[1];
    txf_live->none = back[2];
    txf_live->found = back[3];
    free(owner);
    free(table);
    char out[256];
    assert(txf_status(out, sizeof(out)) > 0 &&
           strstr(out, "installed=1 intact=1 stage=armed hits=1 misses=") && strstr(out, " failures=0 "));
    txf_check();
    assert(txf_intact);
    X4P(TXF_NOTE)[2] ^= 1;
    txf_check();
    txf_check();
    assert(!txf_intact && txf_failures == 1);
    txf_restore();
    assert(txf_installed && !strcmp(txf_stage, "restore_foreign"));
    X4P(TXF_NOTE)[2] ^= 1;
    txf_restore();
    assert(!txf_installed && txf_restored && !memcmp(X4P(TXF_LOOK) - 0x10, before, sizeof(before)));
    VirtualFree(txf_page, 0, MEM_RELEASE);
    txf_page = NULL;
    txf_live = NULL;
    txf_restored = 0;
    txf_failures = 0;
    txf_stage = "idle";
    stats.active = saved_active;
    ui_thread = saved_ui;
    assert(VirtualFree(image, 0, MEM_RELEASE));
    image = prior;
    puts("texture find on X4.exe: the stubs on a table, the pins' view, tamper, restore PASS");
}
