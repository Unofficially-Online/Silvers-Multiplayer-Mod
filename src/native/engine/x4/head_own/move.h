/* Local owner cells and the native camera instructions shared by both implementations. */
static const unsigned char hown_judge_head[HOWN_JUDGE_SITE_SIZE] = {0x41, 0xb0, 0x01, 0x41, 0x0f, 0xb6, 0xd0};
/* The stub's cell: this client's own player (NULL: every Move judges), resets skipped, resets kept. */
static volatile struct {
    void *own;
    LONG64 skipped, kept;
} __attribute__((aligned(16))) hown_judge;
/* The native call saves SITE+5. Foreign Moves skip the padding and the reset call.
 * Both builds use this emitter so the synthetic native call exercises the exact instruction stream. */
static unsigned hown_judge_write(unsigned char *p, volatile void *cell) {
    static const unsigned char tail[] = {
            0x49,
            0x8b,
            0x03,                 /* mov rax,[r11]: this client's own player */
            0x48,
            0x85,
            0xc0,                 /* test rax,rax */
            0x74,
            0x10,                      /* je keep: nobody named, X4's own check */
            0x4c,
            0x39,
            0xf8,                 /* cmp rax,r15: the Move's player */
            0x74,
            0x0b,                      /* je keep */
            0xf0,
            0x49,
            0xff,
            0x43,
            0x08,       /* lock inc qword [r11+8]: skipped */
            0x48,
            0x83,
            0x04,
            0x24,
            HOWN_JUDGE_RESUME_SKIP,   /* add qword [rsp],7: X4's no-reset target, after the reset's call */
            0xc3,                           /* ret */
            0xf0,
            0x49,
            0xff,
            0x43,
            0x10,       /* keep: lock inc qword [r11+16] */
            0xc3};                          /* ret: on to the call */
    const uint64_t at = (uint64_t)(uintptr_t)cell;
    unsigned n = 0;
    memcpy(p + n, hown_judge_head, HOWN_JUDGE_SITE_SIZE);
    n += HOWN_JUDGE_SITE_SIZE;
    p[n++] = 0x49;
    p[n++] = 0xbb;
    memcpy(p + n, &at, 8);
    n += 8;   /* mov r11,&cell */
    memcpy(p + n, tail, sizeof(tail));
    n += (unsigned)sizeof(tail);
    return n;
}

/* The two builds pin the entire reset decision, its overwritten instructions and the reset call. */
static int hown_judge_pins(void) {
    return hash_ok(X4B(pnat_base, HOWN_JUDGE), HOWN_JUDGE_SIZE, HOWN_JUDGE_SHA) &&
           !memcmp(X4B(pnat_base, HOWN_JUDGE_SITE), hown_judge_head, HOWN_JUDGE_SITE_SIZE) &&
           X4B(pnat_base, HOWN_JUDGE_CALL)[0] == 0xe8;
}
static int hown_judge_target(void) {
    int32_t rel;
    memcpy(&rel, X4B(pnat_base, HOWN_JUDGE_CALL) + 1, 4);
    return X4REL(HOWN_JUDGE_CALL + 5u, rel) == HOWN_JUDGE_RESET;
}

static const unsigned char hown_blur_head[9] = {
        0x49, 0x8b, 0x5f, 0x70, 0x48, 0x85, 0xdb, 0x74, 0x22};   /* site + test's rest + je 0x7114b5 */
static volatile struct {
    void *own;
    LONG64 skipped, kept;
} __attribute__((aligned(16))) hown_blur;
static const float *hown_blur_global;

#ifndef X4MP_RUST_HEAD_OWN
static void *hown_first_player_in(const unsigned char *universe) {
    void *player;
    return universe && read_local(universe + HOWN_UNIVERSE_PLAYER, &player, sizeof(player)) ? player : NULL;
}

static int hown_blur_read(float *value) {
    return hown_blur_global && read_local(hown_blur_global, value, sizeof(*value));
}
#endif

/* Preserve the test flags for the local player or an empty cell. Other players skip to the
 * pause branch target. Both return paths may clobber rax and r11. */
static unsigned hown_blur_write(unsigned char *p, volatile void *cell, const void *past) {
    static const unsigned char tail[] = {
            0x49, 0x8b, 0x03,                 /* mov rax,[r11]: this client's own player */
            0x48, 0x85, 0xc0,                 /* test rax,rax */
            0x74, 0x1c,                      /* je keep: nobody named, X4's block */
            0x4c, 0x39, 0xf8,                 /* cmp rax,r15: the Move's player */
            0x74, 0x17,                      /* je keep */
            0xf0, 0x49, 0xff, 0x43, 0x08,       /* lock inc qword [r11+8]: skipped */
            0x48, 0x83, 0xc4, 0x08,            /* add rsp,8: the call's return address off */
            0xff, 0x25, 0x00, 0x00, 0x00, 0x00}; /* jmp [rip]: the block's end (the address follows) */
    static const unsigned char keep[] = {
            0xf0, 0x49, 0xff, 0x43, 0x10,       /* keep: lock inc qword [r11+16] */
            0x48, 0x83, 0x04, 0x24, HOWN_BLUR_RESUME_SKIP,   /* add qword [rsp],2: back at the je */
            0x48, 0x85, 0xdb,                 /* test rbx,rbx: X4's test, its flags for the je */
            0xc3};                          /* ret */
    const uint64_t at = (uint64_t)(uintptr_t)cell, to = (uint64_t)(uintptr_t)past;
    unsigned n = 0;
    memcpy(p + n, hown_blur_head, 4);
    n += 4;                  /* mov rbx,[r15+0x70] */
    p[n++] = 0x49;
    p[n++] = 0xbb;
    memcpy(p + n, &at, 8);
    n += 8;   /* mov r11,&cell */
    memcpy(p + n, tail, sizeof(tail));
    n += (unsigned)sizeof(tail);
    memcpy(p + n, &to, 8);
    n += 8;
    memcpy(p + n, keep, sizeof(keep));
    n += (unsigned)sizeof(keep);
    return n;
}
