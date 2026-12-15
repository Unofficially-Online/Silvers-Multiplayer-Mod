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

/* ---- The Linear step's vtable entry (the preview hold) ---- */

#define NLH_STEP_SLOT 0x2c4f680u /* slot 14 of the Linear flight model's vtable 0x2c4f610 */
#define NLH_STEP 0xeb27c0u /* the Linear step the entry holds */
#define NLH_STEP_SIZE 0x145cu
#define NLH_STEP_SHA "7920e6e4ff99bf0d0c348eeab202b0a21f5e9d69c4005ba75d302eac7ea0c8a4"
/* The Linear step: the model, its pose, the step's dt and the time its caller supplies. */
typedef void (*nlh_step_fn)(void *, const void *, float, double);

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
