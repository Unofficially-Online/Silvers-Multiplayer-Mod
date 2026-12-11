/* Dock store, types: X4's rule and the offsets it reads, the layout numbers, the refusal record and the stop
 * reason, which the C and Rust sides, the gate and the tests share (determinism/flight/dock_store.h).
 * Included first by the module, in C and in Rust. */

/* ---- X4 facts ---- */

#define DKS_MAY 0x418250u /* (container, ship, flag, flag, flag): may the docked ship go into storage */
#define DKS_PLAYER_LAST X4_OFF_PLAYER_LAST_CONTROLLED_SHIP_ID /* U::Player: the ID of the ship it flew last */
#define DKS_FPC_AREA_ID X4_OFF_FIRST_PERSON_CONTROLLER_FLOOR_COMPONENT_ID
#define DKS_FPC_AREA 0x398u
#define DKS_AREA_FLAGS 0xe8u

typedef unsigned char (*dks_may_fn)(void *, void *, unsigned char, unsigned char, unsigned char);

/* ---- Constants ---- */

#define DKS_STOP_REASON 233u
#define DKS_PAGE 0x1000u
#define DKS_TRAMP 16u
#define DKS_DEPTH 24u
/* Why a ship stays, in the status row's order: aboard, pad, last. */
enum {
    DKS_ABOARD = 0,
    DKS_PAD = 1,
    DKS_LAST = 2,
    DKS_WHYS = 3
};
/* The refusal counters per slot: slot 0 unused, then 1..PILOT_SLOTS. */
#define DKS_SLOT_ROWS (PILOT_SLOTS + 1u)
/* A refusal: why, for which slot, at which tick. */
typedef struct {
    unsigned why, slot;
    uint64_t tick;
} dks_refusal;
