/* Pilot teleport, types: X4's code and data the module uses, the function types tests replace and the
 * per-slot record, shared by the C module and its Rust shell (players/slots/pilot_teleport.h). Needs the
 * gate's Windows types (LONG64).
 * History: docs/native/history/pilot_teleport.md */

#ifndef LOCKSTEP_PILOT_TELEPORT_TYPES_H
#define LOCKSTEP_PILOT_TELEPORT_TYPES_H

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

/* ---- Function types (X4's, tests replace them) ---- */

typedef void (*ptele_fn)(void *self, void *target, double time, void *room, void *place,
                         unsigned char control, unsigned char posted, unsigned char bare);
typedef unsigned char (*ptele_teleport_fn)(void *, void *, unsigned char, unsigned char, unsigned char,
                                           unsigned char, double, void *, void *, unsigned char);
typedef int (*ptele_may_fn)(void *, void *, unsigned char, unsigned char);
typedef void (*ptele_notice_fn)(void *, unsigned, unsigned, unsigned, void *);

/* ---- The per-slot record ---- */

typedef struct {
    volatile LONG64 applied, held;
    uint64_t room;
    int board;
    unsigned char board_flag;
    unsigned char *board_room;
    uint64_t board_id, board_tick; /* the board (board.h): noted, due */
    __attribute__((aligned(16))) float board_place[16];
} ptele_slot;

#endif
