/* Foot slots: players 2..N get up, walk and sit down as player 1 does, the same on every PC.
 * X4 runs a stand-up and a walk only for its own player. Here each step runs in the slot's own scope.
 * It also covers docked seats, posts, posts aboard another player's ship and the pilot chair.
 * Turn on: native_gate_pilot_foot_slots (on by default; needs native_gate_pilot_foot).
 * Parts, on by default: native_gate_pilot_chair, native_gate_pfslot_seed and _settle.
 * History: docs/native/history/pilot_foot_slots.md */

/* How it works.
 * Every step runs on every PC at the same tick, in slot k's scope, where X4's player singleton is slot k's
 * player with its walking bank swapped in. A stand-up releases the seat's controller, makes the player's
 * first-person controller, and places it as X4's own stand-up does. X4's per-frame walking update is called
 * for the singleton and then for every walking slot in its scope. A sit-down takes the ship's controls again,
 * or seats the slot at a docked ship, a post, or another ship of its own. Each tick's receipt holds every
 * walker's bank and pose. */

/* Entry points (callers in players/input/ and players/slots/ unless named).
 *   pfslot_arm(), pchair_arm(), pfslot_seed_arm(), pfslot_settle_arm()
 *                            pilot_foot_slots_lua.h: the probe at arming, UI thread, before the first tick
 *   pfslot_pass(tick)        pilot_native.h, stock mode: hook, reseats, undocked takes, walker checks
 *   pfslot_frame()           pilot_native.h, after this tick's replay: the receipt
 *   pfslot_frame_text(...)   pilot_stock.h: the receipt's text
 *   pfslot_get_up(k, now, value)   pilot_stock.h: slot k's replayed GET_UP, in scope k
 *   pfslot_sit_down(k)       pilot_helm.h, pilot_slots.h, presentation/ui/menus/ui_compslot.h
 *   pfslot_stand(k, ...)     pilot_start.h, pilot_teleport.h: a stand-up without X4's placement
 *   pfslot_lose(k)           pilot_death.h: a walker's ship is gone
 *   pfslot_bank_exchange(k), pfslot_chair_seat(k)   pilot_slots.h: scope entry and exit; a seat
 *   pfslot_status(out, size), pfslot_restore()      pilot_stock.h's status row; pilot_native.h at the stop
 *   pfslot_update(fpc)       called by X4: the re-pointed call of the walking update, frame thread
 *   Questions: pfslot_walking_fpc, pfslot_seat_lookup, pfslot_fpc_of, pfslot_seat_docked, pfslot_ship_docked,
 *   pfslot_sit_term, pfslot_may_post, pfslot_claim_ok, pfslot_any_walking, pfslot_getup_due,
 *   pfslot_canon_seated, pfslot_own_walking. */

/* Switches and status (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_foot_slots   on by default; needs native_gate_pilot_foot and the stock slots
 *   native_gate_pilot_chair        on by default: the chair's animation at a sit-down and a stand-up
 *   native_gate_pfslot_seed        on by default: a stand-up starts from the slot's own seat
 *   native_gate_pfslot_settle      on by default, a stopgap: a seated controller's pose reset to rest
 *   Stop reasons: PFOOT_STOP_REASON (players/on_foot/pilot_foot.h); PCHAIR_STOP_REASON for the chair.
 *   Status: pfslot_status, a fragment of the stock status row (with pchair_status); tools parse its keys. */

/* Parts, in include order (each needs only the ones above it):
 *   players/on_foot/pilot_foot_slots/types.h         types and constants (no variable, no function)
 *   players/on_foot/pilot_foot_slots/bank.h          failing and slot k's walking bank
 *   players/on_foot/pilot_foot_slots/lookup.h        looking up a seat
 *   players/on_foot/pilot_foot_slots/chair.h         the pilot chair of slots 2..N
 *   players/on_foot/pilot_foot_slots/docked.h        a docked ship's seat
 *   players/on_foot/pilot_foot_slots/take.h          the seat's take
 *   players/on_foot/pilot_foot_slots/posts.h         secondary posts
 *   players/on_foot/pilot_foot_slots/sit.h           sitting down
 *   players/on_foot/pilot_foot_slots/stand.h         standing up, its seed and settle poses, a lost ship
 *   players/on_foot/pilot_foot_slots/update.h        the walking update and questions other modules ask
 *   players/on_foot/pilot_foot_slots/pass.h          the pass and the receipt
 *   players/on_foot/pilot_foot_slots/arming.h        pins and arming
 *   players/on_foot/pilot_foot_slots/chair_arming.h  the pilot chair's pins and arming
 *   players/on_foot/pilot_foot_slots/status.h        the status part */

#include "players/on_foot/pilot_foot_slots/types.h"

/* ---- State ---- */

static pfslot_fns pfslot_fn; /* set at arming (UI thread); tests set their own */
/* Per slot: the frame thread, in or around slot k's scope. */
static pfslot_slot pfslots[PILOT_SLOTS + 1];
/* Arming, the hook and the stage: UI thread at arming, frame thread in the pass. */
static int pfslot_armed, pfslot_failed, pfslot_pins_checked, pfslot_hook_installed;
static unsigned char pfslot_site_patched[5];
static uint64_t pfslot_update_tick;
static const char *pfslot_stage = "off", *pfslot_why = "-";
/* Counters of the status (interlocked). */
static volatile LONG64 pfslot_hook_calls, pfslot_late, pfslot_getups_claimed, pfslot_dying_skips;
static void vsc_fpc_rescene(
        unsigned char
                *fpc); /* determinism/attention/view_scenes.h: an FPC's character into its zone's scene */
static int rc_read_original(unsigned rva, unsigned char *copy,
                            unsigned size); /* determinism/attention/region_camera.h: its patches as X4's */

/* ---- Pins ---- */

static const struct {
    unsigned rva, size;
    const char *sha;
} pfslot_pin_table[] = {
        {0x716d80u, 0xa0,
         "799f73503d1970523fe2e4f5e9d49765d5f064ee1075a5165a386c928d13d1db"}, /* may stand up */
        {0x70eee0u, 0xc5,
         "cbfda6c137772e7a8e953f36f47af499bd3fcf7ec7e6a208c1024f7377810e39"}, /* the FPC unless the singleton has one */
        {0xd7f8d0u, 0x1a6f,
         "e703bcdc053ab3b42cbb1bdf1269fa90eb5cadb7b07b981b47cf0d251db47e1d"}, /* the walking update */
        {0xd81ec0u, 0x46f,
         "b1214c17c25e0ce8060da52b5d4a69159dfd89d74975f6bffd3092ec5f77ae8c"}, /* the FPC's pose (first update at +0x80) */
        {0x717c30u, 0x298,
         "91972c68e91f771f7366c9522d6864ee3bdb8782ade6955fad7f22964e1a06a5"}, /* the direct placement */
        {0x8d3f60u, 0xa6,
         "6be169d571c8b043238d1fccd2b6854f18dc42f11ebddd3a7043568fbd8c70bd"}, /* control position -> connection type */
        {0x455f90u, 0x8a,
         "c8e8ac2a8a45a68206392e25ce4d0c5d8fe3c54eb5a30f3aa99fef8f39b7fc9c"}, /* the ship's stand-up connection */
        {0x771430u, 0x8a,
         "5334855facc9ccec856d9a78ebfc0da5220958b8c4f470c4cc4bbafc45d6f5e5"}, /* the dock's */
        {0x7176f0u, 0x391,
         "7d20eeec5b27c2a81840902abef34d6bd28c9023a91cd1ebab6c904c7b682d74"}, /* the placement of a tagged connection */
        {0x455f20u, 0x6b,
         "1e6b432c3a126d022e34fee5d94b2c42a7f5bc3d060850101f47443879f3a654"}, /* the ship's connection record */
        {0x7713c0u, 0x6b,
         "21d7e35b1eda7bb38a1f68e271b99e70a8845783df4d9511a60e2b2b54ddd79e"}, /* the dock's */
        {0xcb170u, 0x7e,
         "15bdf418895812f828a0e1ccec525e68d5afa9bf0edda94ebf87978ae79062af"}, /* a tag in a record's tags */
        {0x7172dau, 0xce,
         "226d36091a9a390a1a7160d252042b0320751337051b8ca18d174d4e12c644fc"}, /* 716e20's placement and control position none */
        {0xd7d2e0u, 0x84,
         "bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"}, /* in its seat: the camera, a control position */
        {0xd83220u, 0xfd,
         "53a8b16b72bb867d2eb6a54d59ea18a15bd1c623533de2237c6418a550c10582"}, /* the FPC's base pose: the camera's (pfslot_seed) */
        {0x75d110u, 0x142,
         "5dda1ded31999c6c7984952e2fef76d8d458d3571186e2e78740e8a3f3180c57"}, /* the seat's UI anchor */
        {0x706cc0u, 0x39, "-"}}; /* GetUpEvent's handler (bytes checked below) */
/* 706cc0: 716d80, the conversation manager idle, then 716e20(player, 1, 0). */
static const unsigned char pfslot_handler_bytes[0x39] = {
        0x48, 0x3b, 0xd1, 0x75, 0x33, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0xe8, 0xae,
        0x00, 0x01, 0x00, 0x84, 0xc0, 0x74, 0x1d, 0x48, 0x8b, 0x05, 0x53, 0x75, 0x1e, 0x03, 0x83,
        0xb8, 0xa0, 0x01, 0x00, 0x00, 0x01, 0x75, 0x0d, 0x45, 0x33, 0xc0, 0xb2, 0x01, 0x48, 0x8b,
        0xcb, 0xe8, 0x2d, 0x01, 0x01, 0x00, 0x48, 0x83, 0xc4, 0x20, 0x5b, 0xc3};

#include "players/on_foot/pilot_foot_slots/bank.h"
#include "players/on_foot/pilot_foot_slots/lookup.h"
#include "players/on_foot/pilot_foot_slots/chair.h"
#include "players/on_foot/pilot_foot_slots/docked.h"
#include "players/on_foot/pilot_foot_slots/take.h"
#include "players/on_foot/pilot_foot_slots/posts.h"
#include "players/on_foot/pilot_foot_slots/sit.h"
#include "players/on_foot/pilot_foot_slots/stand.h"
#include "players/on_foot/pilot_foot_slots/update.h"
#include "players/on_foot/pilot_foot_slots/pass.h"
#include "players/on_foot/pilot_foot_slots/arming.h"
#include "players/on_foot/pilot_foot_slots/chair_arming.h"
#include "players/on_foot/pilot_foot_slots/status.h"
