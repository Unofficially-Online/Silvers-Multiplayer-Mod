/* Component identity and clock reads, import and attention call signatures, and entry pin data. */
#define LKEY_IMPORT 0x8e2ec0u /* the component import (UniverseClass::Import 0x8dc5f0 and itself per child) */
#define LKEY_ATTENTION 0x3d5660u /* U::Component::SetAttention(object, level) */
#define LKEY_PIN 0x20u
#define LKEY_GAME_TIME 0x6b60e38u /* the game time global (double) */
static const unsigned lkey_rva[LKEY_SITES] = {LKEY_IMPORT, LKEY_ATTENTION};
static const unsigned lkey_head[LKEY_SITES] = {5u, 7u};
/* SetAttention's pin stops before 0x3d567d: determinism/attention/view_points/view_points.h
 * rewrites that call (ff 90 f8 15 00 00 -> ff 15 <disp>) at the boot, before this module arms
 * (kob1, 10 Dec: both clients refused why=pins with the whole 0x20 pinned). */
static const unsigned lkey_pin_len[LKEY_SITES] = {LKEY_PIN, 0x1du};
static char lkey_why_text[64];
static const unsigned char lkey_pin[LKEY_SITES][LKEY_PIN] = {
        {0x4c, 0x89, 0x4c, 0x24, 0x20, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x48,
         0x89, 0x4c, 0x24, 0x08, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57},
        {0x40, 0x55, 0x56, 0x48, 0x83, 0xec, 0x58, 0x8b, 0xea, 0x48, 0x8b, 0xf1, 0x83, 0xfa, 0x01, 0x75,
         0x14, 0x80, 0xb9, 0xd1, 0x00, 0x00, 0x00, 0x00, 0x74, 0x0b, 0x48, 0x8b, 0x01, 0xff, 0x90, 0xf8}};
typedef void *(*lkey_import_fn)(void *a, void *b, void *c, void *d, uint64_t e);
typedef uint64_t (*lkey_attention_fn)(void *object, uint64_t level, void *r8, void *r9);
static int lkey_mode, lkey_installed;
static const char *lkey_why = "off";
static unsigned char *lkey_page;
static unsigned char lkey_patched[LKEY_SITES][5];
static lkey_import_fn lkey_import_test; /* tests: in place of the trampolines */
static lkey_attention_fn lkey_attention_test;
static int lkey_joiner_test = -1; /* tests: join_import_active's answer (-1: the real one) */
#define LKEY_PAGE_STUB(i) ((i) * 0x40u)
#define LKEY_PAGE_TRAMPOLINE(i) ((i) * 0x40u + 0x20u)
/* The game time at the scope's entry: TLS+0x300 next to the word (0 in the tests' own word), and
 * the global. */
static double lkey_tls_time(const uint64_t *rng) {
    double t = 0;
    if (!lstr_word_test && rng) {
        memcpy(&t, (const unsigned char *)rng - 0x18, 8);
    }
    return t;
}
static double lkey_game_time(void) {
    double t = 0;
    if (image) {
        read_local(X4P(LKEY_GAME_TIME), &t, 8);
    }
    return t;
}
static uint64_t lkey_saved_of(const unsigned char *component) {
    uint64_t runtime = 0;
    if (!component || !read_local(component + 8, &runtime, 8) || !runtime) {
        return 0;
    }
    return world_identity_lookup(runtime);
}
/* The X4 return address as an image RVA (0: none or outside the image). */
static uint32_t lkey_caller_rva(const void *ret) {
    const unsigned char *p = ret;
    if (!p || !image || p < image || p >= X4P(0x6fa9000u)) {
        return 0;
    }
    return (uint32_t)X4R(p);
}
static uint64_t lkey_runtime_of(const unsigned char *component) {
    uint64_t runtime = 0;
    if (!component || !read_local(component + 8, &runtime, 8)) {
        return 0;
    }
    return runtime;
}
