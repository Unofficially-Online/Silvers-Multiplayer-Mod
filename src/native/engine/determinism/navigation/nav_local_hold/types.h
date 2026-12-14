/* Nav local hold, part: X4's refresh site, the page layout, X4's entry bytes, the row limits, the
 * original's test as read before it runs and the hold's phases: what the tests, the watch, the C module
 * and the Rust port share (included first by the umbrella and by the Rust shell). */

/* ---- X4 facts and the page ---- */

#define NRW_STOP_REASON 198u
#define NRW_ENTRY 0xea2a20u
#define NRW_RESUME 0xea2a25u
#define NRW_SIZE 537u
#define NRW_SHA "d301bea94b279ddce92ced403bafdd17a90ed2eb83c5cc5944cf2ae600fc4a4f"
#define NRW_SELECTOR 0x38f4ee4u
#define NRW_STAMP 0xc0u
#define NRW_CURSOR 0xc8u
#define NRW_OWNER 0x28u
#define NRW_PAGE_ANCHOR 0xea0000u
#define NRW_STUB 0x00u
#define NRW_TRAMP 0x20u
#define NRW_CODE 0x40u
static const unsigned char nrw_original[5] = {0x48, 0x89, 0x74, 0x24, 0x20};
typedef uint64_t (*nrw_fn)(void *, void *, void *, void *);

/* ---- Limits ---- */

#define NLH_ROWS 32u /* the hold's (owner, caller) pairs with a row */
#define NRW_FRAMES 14u /* X4 frames in a row's frames= */

/* ---- The original's test, read before it runs ---- */

/* What the original's test sees: the stamp, the cursor, the owner's ID; refresh when it would refresh. */
typedef struct {
    int ok, refresh, have_now;
    double now, stamp;
    uint32_t sel, cursor;
    uint64_t owner;
} nrw_before;

/* ---- The hold's phases ---- */

enum {
    NLH_NONE = 0,
    NLH_UI = 1,
    NLH_DISPATCH = 2,
    NLH_PRESENT = 3,
    NLH_RENDER = 4,
    NLH_VIEW = 5
};
