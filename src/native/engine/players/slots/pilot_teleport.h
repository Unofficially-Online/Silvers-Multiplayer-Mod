/* Pilot teleport: X4's teleports of a player on foot, done for players 2..N without breaking the seat.
 * X4 moves a player who stands where nobody may, boards a docked suit into a ship, and takes a walker home
 * with the undock key. Its own handler would stand players 2..N up and connect them, so their TeleportEvent
 * puts them in the room at X4's place, in their own scope.
 * Turn on: native_gate_pilot_teleport = true (default; needs pilot_foot_slots and _foot_bodies).
 * Limits: X4 taking a slot player anyway stops the session (222).
 * History: docs/native/history/pilot_teleport.md */

/* How it works.
 * U::Player's teleport handler (vtable slot 76) points at ours. For a walking slot player P_k with a place,
 * in slot k's scope: the upward pointer to the room, then X4's room handler sets the place, as the
 * transporter does; no stand-up and no ConnectTo. Any other event for a slot's player is held and counted;
 * X4's own player and every other entity get X4's handler. A suit's event is only noted, and the death
 * module's pass boards it the next tick. Every client does the same at the same tick. */

/* Entry points (Lua methods in players/slots/pilot_teleport/pilot_teleport_lua.h; other callers named).
 *   ptele_arm()                  gate.pilot_teleport: UI thread, after gate.pilot_foot_slots and
 *                                gate.pilot_foot_bodies, before the first tick
 *   ptele_arm_using()            tests (and ptele_arm): arming with test functions
 *   ptele_take_rows()            gate.pilot_teleport_frame: the PILOT_TELEPORT rows since the last call
 *   ptele_pass(tick)             pilot_native.h's pass: every tick, before the foot slots'; 0 stops (222)
 *   ptele_restore()              pilot_native.h's restore: an abnormal stop, after the bodies' restore
 *   ptele_status(out, size)      pilot_stock.h's status: the teleport part of its row
 *   ptele_handler(...)           X4: U::Player's vtable slot 76, the TeleportEvent's dispatch
 *   ptele_board_on, ptele_board  pilot_death.h's way home, pilot_start.h: a suit boards, the next tick
 *   ptele_undock_key(k)          pilot_death.h pvehk_home_key: slot k's replayed UNDOCK on foot
 *   ptele_moved(k)               pilot_slots.h (pslot_moved_note): a scope's exit parent check failed */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_pilot_teleport   true (default); needs native_gate_pilot_foot_slots and
 *                                native_gate_pilot_foot_bodies
 * Stop reason PTELE_STOP_REASON 222; ptele_why names it (slot_camera, slot_connected, an entry lost, a
 * fault). */

/* Parts, in include order (each needs only the ones above it):
 *   pilot_teleport/rows.h      the PILOT_TELEPORT rows of the probe
 *   pilot_teleport/apply.h     a walking slot's move: X4's room handler with X4's place
 *   pilot_teleport/board.h     a suited slot boards the ship it left (the death module's pass)
 *   pilot_teleport/undock.h    the undock key on foot
 *   pilot_teleport/handler.h   U::Player's slot 76 as ours, and its install
 *   pilot_teleport/failsafe.h  X4 took a slot player: the tick check and the restore
 *   pilot_teleport/install.h   pins, X4's functions, arming
 *   pilot_teleport/status.h    the status part */

/* ---- X4's code and data the parts use ---- */

#define PTELE_STOP_REASON 222u
#define PTELE_ENTRY 0x2b32c08u /* U::Player vtable 0x2b329a8, slot 76 */
#define PTELE_HANDLER 0x7052f0u /* U::Player::vfunc76 */
#define PTELE_DISPATCH_SLOT 0x2ba98a0u /* U::TeleportEvent's vtable 0x2ba9890, slot 2 */
#define PTELE_DISPATCH 0x9b1f80u
#define PTELE_SET_CAMERA 0x97df60u /* the Universe's camera (+0x3c8) and its UI notice */
#define PTELE_ROOM_FLAG 0x68u /* a room X4's handler refuses when this dword is not 0 */
#define PTELE_ROOM_ASK (0x1398u / 8u) /* ...or when this vfunc answers 0 */
#define PTELE_DOMAIN 0x50544c45504f5254ULL /* "PTLEPORT" */
#define PTELE_TELEPORT_TO 0x7154b0u /* (player, target, control position, 1, 0, 1, time, room, offset, 0) */
/* (player, target, control position, 1): 1 = X4 may take the player there */
#define PTELE_MAY_TELEPORT 0x715330u
#define PTELE_NOTICE 0x1257950u /* the UI's notice of an action (71b190: 0xd3, 8, 0x4d, 0x31c0f60) */
#define PTELE_NOTICE_OWNER 0x6cf1890u
#define PTELE_NOTICE_DATA 0x31c0f60u
#define PTELE_ROWS 8u
#define PTELE_ROW 200u

/* ---- State ---- */

typedef void (*ptele_fn)(void *self, void *target, double time, void *room, void *place,
                         unsigned char control, unsigned char posted, unsigned char bare);
static ptele_fn ptele_original; /* tests: in place of X4's handler */
static pfbody_room_fn ptele_room_handler; /* 55d2a0 (the image's at the arming, a test's) */
static void (*ptele_set_camera)(void *camera); /* 97df60 */
static unsigned char (*ptele_room_ok_test)(void *room); /* tests: in place of the room's vfunc 0x1398 */
/* ptele_failed is in pilot_inputs.h (the stop reason) */
static int ptele_armed, ptele_installed, ptele_pins_checked;
static unsigned ptele_failed_slot;
static const char *ptele_stage = "off", *ptele_why = "-";
static volatile LONG64 ptele_applied, ptele_held, ptele_refused, ptele_passed, ptele_cameras_back,
        ptele_taken_off, ptele_kept;
/* Every applied move folded: written by the handler and the board, one at a time inside the step. */
static uint64_t ptele_digest = PTELE_DOMAIN;
typedef struct {
    volatile LONG64 applied, held;
    uint64_t room;
    int board;
    unsigned char board_flag;
    unsigned char *board_room;
    uint64_t board_id, board_tick; /* the board (board.h): noted, due */
    __attribute__((aligned(16))) float board_place[16];
} ptele_slot;
static volatile LONG64 ptele_board_noted, ptele_board_done, ptele_board_gone;
/* Per slot: the handler writes it on the simulation thread; the death module's pass reads the board. */
static ptele_slot ptele_slots[PILOT_SLOTS + 1];
/* The rows: written by the handler, taken by the probe's frame between steps. */
static char ptele_rows[PTELE_ROWS][PTELE_ROW];
static unsigned ptele_row_count;
static volatile LONG64 ptele_rows_dropped;

/* ---- Pins ---- */

static const struct {
    unsigned rva, size;
    const char *sha;
} ptele_pin_table[] = {
        {PTELE_HANDLER, 0x7ad,
         "c1344ac923adb1aca9fcf4ef5ed44173145a42631183992a873e131a6d61443c"}, /* vfunc76: its tests and the success event */
        {PTELE_DISPATCH, 0xcd,
         "40f56590a12b083aa33625da39d3a2fa7633684c49f396943b7a12270522c211"}, /* the event's fields into slot 76 */
        {0x7154b0u, 0x11ba,
         "7f5210c56c082b9baf59be35b6d58c1f4072ee18a3ddcd57ffdd0bea9d77d9ce"}, /* TeleportTo: the event built */
        {0x7143c0u, 0xcbc,
         "31cf74b2a1a5f4c57e16f2b024ae3dd54faa13ccfdd1b60623db23f58252c65d"}, /* the target: no draw on this path */
        {0x713600u, 0x120,
         "08e00ac261731c60f6720c156363151feecaea3094847c03e58aec4a128ece93"}, /* the decision and its TeleportTo call */
        {0x713c11u, 0x3a,
         "bdf5ab3336e1225540432dfd061f19ee253cff18d734f98bd91d6a0bc5e52aa8"}, /* the fade after it (0x713c3f) */
        {0x74cd30u, 0x182,
         "9920467f27e46e6d87922129f93ea58885d2dae1535ce8619a782b4f7b2bf228"}, /* the volume test (bit 40) */
        {PFBODY_ROOM_HANDLER, PFBODY_ROOM_SIZE, PFBODY_ROOM_SHA}, /* 55d2a0: the place in the room */
        {PTELE_SET_CAMERA, 0x90,
         "fabbba3eb786506eb40aafeb0b2e25dcf9841d45b6cb523a150b1856ef4deb47"}, /* the camera setter (the restore) */
        {0x71b190u, 0x525,
         "34f00e13ce4c53be686e7fdd941add01fcfc5172b75af9aa7896491e91596518"}, /* UNDOCK's handler: what the key does on foot */
        {PTELE_MAY_TELEPORT, 0x176,
         "243c9e1b022fd3ab0c0d6efdb7a166b7c9587b7b31bc74a39d575f269ee427ae"}, /* may X4 take the player there */
        {PTELE_NOTICE, 0x4f,
         "49413c6fba9dc915f92b1f477e5c72924d8f0d5ec6d4cff0c7e47aadf0090d65"}}; /* the UI's notice of an action */
#define PTELE_PIN_COUNT (sizeof(ptele_pin_table) / sizeof(*ptele_pin_table))

/* ---- A failure (stop 222) ---- */

static int ptele_fail(const char *why) {
    ptele_stage = "failed";
    if (!strcmp(ptele_why, "-")) {
        ptele_why = why;
    }
    ptele_failed = 1;
    pnat_async_fail(why);
    return 0; /* stop reason 222 */
}

/* ---- Parts ---- */

#include "players/slots/pilot_teleport/rows.h"
#include "players/slots/pilot_teleport/apply.h"
#include "players/slots/pilot_teleport/board.h"
#include "players/slots/pilot_teleport/undock.h"
#include "players/slots/pilot_teleport/handler.h"
#include "players/slots/pilot_teleport/failsafe.h"
#include "players/slots/pilot_teleport/install.h"
#include "players/slots/pilot_teleport/status.h"
