/* X4's object-code generator. Check both RIP-relative references and the intervening
 * wrap and increment before allowing any local preview to rewind its counter. */
#define UICODE_COUNTER 0x38f0ae8u   /* X4's object-code counter (u32, 1..0x1000000) */
#define UICODE_LOAD 0x6ea785u
#define UICODE_STORE 0x6ea7acu
#define UICODE_SPAN 0x2eu
#define UICODE_WRAP 0xffffffu
#define UICODE_LOCAL_MAX 0x1000u /* more codes than this in one window: no preview (a load), never put back */
/* The bytes between the two references must match the supported builds. */
static const unsigned char uicode_between[33] = {
        0x44, 0x8b, 0xd1, 0x33, 0xc9, 0x41, 0xbb, 0xfb, 0xff, 0xff, 0xff, 0x3d, 0x00, 0x00, 0x00, 0x01, 0x48,
        0xbb, 0x0d, 0x00, 0x00, 0x80, 0x02, 0x00, 0x00, 0x80, 0x0f, 0x43, 0xc1, 0x44, 0x8d, 0x48, 0x01};

#define UICODE_GENERATOR 0x6ea780u
static volatile uint32_t *x4_object_counter(void) {
    return (volatile uint32_t *)(void *)X4P(UICODE_COUNTER);
}
static int uicode_sites_ok(void) {
    unsigned char b[UICODE_SPAN];
    int32_t load, store;
    if (!image || !read_local(X4P(UICODE_LOAD), b, sizeof(b))) {
        return 0;
    }
    if (b[0] != 0x8b || b[1] != 0x05 || memcmp(b + 6, uicode_between, sizeof(uicode_between))) {
        return 0;
    }
    const unsigned at = UICODE_STORE - UICODE_LOAD;
    if (b[at] != 0x44 || b[at + 1] != 0x89 || b[at + 2] != 0x0d) {
        return 0;
    }
    memcpy(&load, b + 2, 4);
    memcpy(&store, b + at + 3, 4);
    return X4REL(UICODE_LOAD + 6u, load) == UICODE_COUNTER &&
           X4REL(UICODE_STORE + 7u, store) == UICODE_COUNTER;
}
