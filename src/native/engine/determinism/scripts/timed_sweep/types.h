/* Timed sweep, types part (included first by timed_sweep.h and by rust.h): X4 facts, the pinned bytes, the
 * modes and scopes, the row record and the sweep's function type. */

#define TSW_ENTRY 0xa213a0u
#define TSW_HEAD 6u /* push rbp; push r12; push r14 */
#define TSW_PIN_A 0x28u /* entry .. the TLS init test */
#define TSW_PIN_B_AT 0x2du
#define TSW_PIN_B 0x1bu /* the compare of the next sweep time with TLS+0x300 and its ja */
#define TSW_NEXT X4_OFF_INFLUENCE_LIST_NEXT_SWEEP /* double: the list's next sweep time */
#define TSW_STUB 0x00u
#define TSW_TRAMPOLINE 0x20u
#define TSW_ROWS 4096u
static const unsigned char tsw_pin_a[TSW_PIN_A] = {
        0x40, 0x55, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xec, 0x28, 0x65, 0x48,
        0x8b, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0x48, 0x8b, 0xe9, 0x41, 0xbf, 0x10, 0x00,
        0x00, 0x00, 0x4c, 0x8b, 0x30, 0x43, 0x80, 0x3c, 0x37, 0x00, 0x75, 0x05};
static const unsigned char tsw_pin_b[TSW_PIN_B] = {0xf2, 0x0f, 0x10, 0x45, 0x40, 0x41, 0xbc, 0x00, 0x03,
                                                   0x00, 0x00, 0x66, 0x43, 0x0f, 0x2f, 0x04, 0x34, 0x0f,
                                                   0x87, 0x77, 0x01, 0x00, 0x00, 0x48, 0x89, 0x5c, 0x24};

/* ---- State ---- */

enum {
    TSW_OFF,
    TSW_ON,
    TSW_OBSERVE
};
enum {
    TSW_BY_RENDER,
    TSW_BY_CAMERA,
    TSW_BY_UI,
    TSW_BY_PRESENT,
    TSW_BY_VIEW,
    TSW_BY_CACHE,
    TSW_BY_MAIN,
    TSW_BY_N
};
static const char *const tsw_by_names[TSW_BY_N] = {"render", "camera", "ui",  "present",
                                                   "view",   "cache",  "main"};
typedef void (*tsw_fn)(void *list);
typedef struct {
    uint64_t tick;
    double next, now, after;
    unsigned by, swept;
} tsw_row_t;
static int view_cas_bytes(unsigned rva, const unsigned char *expected, const unsigned char *value,
                          unsigned n); /* determinism/attention/view_points/view_points.h */
