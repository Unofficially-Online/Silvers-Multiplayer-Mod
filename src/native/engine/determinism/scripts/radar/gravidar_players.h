/* Gravidar players: every player's sector in every radar pass, as X4 does for player 1's.
 * X4 scans player 1's sector every pass and the others a tenth at a time, so ships near players 2..N looked
 * around ten times less often. Two jumps in Gravidar::Run rerun X4's block for the player's entry with each
 * view point's sector. Turn on: native_gate_gravidar_players (excluded: in sync, but +1.3 ms a step).
 * Also here: native_gate_gravidar_scanned (on, needs the 'shadow' overlap), the zone sort of scanned sectors.
 * History: docs/native/history/gravidar_players.md */

/* How it works.
 * At the kick the MoveWorker lists the other view points' sector indices in gplay_state. Where the pass turns
 * from the player's entry to the others, a stub takes the next listed index as the player's entry and runs
 * X4's block again; at each sector of the turn another stub leaves the listed ones out. The stubs jump, never
 * call, so no frame of ours is on X4's stack. gscan_marks tells gravidar_wide which sectors it scans. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/gravidar_players/gravidar_players_lua.h.
 *   gplay_arm(every)                 lua_gravidar_players, UI thread before the first admitted frame, after
 *                                    the overlap is armed: stub page, sites written with other threads held
 *   gplay_kick(worker)               gravidar.h, MoveWorker at the 'shadow' publish: the pass's list
 *   gplay_done()                     gravidar.h, MoveWorker after the radar join: nothing listed
 *   gplay_owned()                    every gate tick: both sites ours, else the stop text !gplay_owned()
 *   gplay_overlaps, gplay_unpatch_copy   the gate's copy helpers: other modules' pins read X4's bytes
 *   gplay_restore()                  gravidar.h's restore at the stop; also ends gscan and gravidar_turn
 *   gplay_status(out, capacity)      the gravidar_players status row
 *   gscan_arm()                      lua_gravidar_scanned, UI thread before the first frame
 *   gscan_marks(worker, count, marks)  gravidar_wide.h's gwide_scan_marks: MoveWorker at the zone sort
 *   gscan_status(out, capacity)      gravidar.h: the tail of the GRAVIDAR_OVERLAP row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gravidar_players        off (excluded; false in mixed sessions); needs the 'shadow' overlap
 *   native_gate_gravidar_players_test   measurement: N ticks on, then N off, the join's wait split by both
 *   native_gate_gravidar_scanned        default on; needs native_gate_gravidar_overlap */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/scripts/radar/gravidar_players/pass.h     the pass's list of the other players' sectors
 *   determinism/scripts/radar/gravidar_players/scanned.h  the scanned sectors, for gravidar_wide's zone sort
 *   determinism/scripts/radar/gravidar_players/sites.h    the stubs, Run's two sites, arming and restore
 *   determinism/scripts/radar/gravidar_players/status.h   the status row */

/* ---- Run's sites ---- */

#define GPLAY_RUN X4_RVA_GRAVIDAR_RUN
#define GPLAY_RUN_SIZE 4686u
#define GPLAY_RUN_SHA "7fdbcc2998badaec41dea9b363938be23b24be94c881eb74c203cfd899be342c"
#define GPLAY_BLOCK 0x10aef3au /* the player's entry: mov rdx,[r12+0x68d0] .. */
#define GPLAY_MORE 0x10aefd5u /* after it, ecx = 1: mov rax,0xcccccccccccccccd (10 bytes) */
#define GPLAY_MORE_SIZE 10u
#define GPLAY_TURN 0x10af001u /* the turn's loop: cmp r15,[r12+0x68d0] (8 bytes); je GPLAY_NEXT (6) */
#define GPLAY_TURN_SIZE 14u
#define GPLAY_NEXT 0x10af101u
/* the worker's sector records {begin, end}, 0x20 bytes, [0] the sector */
#define GPLAY_W_LIST X4_OFF_GRAVIDAR_SECTOR_LIST
#define GPLAY_W_ENTRY X4_OFF_GRAVIDAR_PLAYER_SECTOR_INDEX
#define GPLAY_MAX 32u
#define GPLAY_STUB_TURN 0x80u
#define GPLAY_CODE 0x100u

/* ---- State ---- */

/* The pass's list: written by the MoveWorker, read by X4's radar thread through the stubs (layout fixed by
 * them). */
typedef struct {
    volatile uint32_t count, pos;
    uint64_t own, index[GPLAY_MAX];
} gplay_table;
static gplay_table gplay_state;
/* The sites: UI thread at arming and restore; any is Interlocked. */
static int gplay_installed, gplay_restored;
static volatile LONG gplay_any;
static unsigned char *gplay_page, gplay_original[2][GPLAY_TURN_SIZE], gplay_patched[2][GPLAY_TURN_SIZE];
static const struct {
    uint32_t rva, size;
} gplay_sites[2] = {{GPLAY_MORE, GPLAY_MORE_SIZE}, {GPLAY_TURN, GPLAY_TURN_SIZE}};
static const unsigned char gplay_expect_more[GPLAY_MORE_SIZE] = {0x48, 0xb8, 0xcd, 0xcc, 0xcc,
                                                                 0xcc, 0xcc, 0xcc, 0xcc, 0xcc};
static const unsigned char gplay_expect_turn[10] = {0x4d, 0x3b, 0xbc, 0x24, 0xd0,
                                                    0x68, 0x00, 0x00, 0x0f, 0x84};
/* Counters of the status row: MoveWorker. */
static uint64_t gplay_passes, gplay_extra, gplay_shared, gplay_nowhere, gplay_failures, gplay_list;
static unsigned gplay_last;
static const char *gplay_stage = "idle";
static unsigned gplay_every;
static uint64_t gplay_wait_us[2], gplay_wait_n[2]; /* test: native_gate_gravidar_players_test */
static void *(*gplay_sector_test)(unsigned point);
static unsigned gplay_points_test; /* tests only: the view points' sectors */

#include "determinism/scripts/radar/gravidar_players/pass.h"
#include "determinism/scripts/radar/gravidar_players/scanned.h"
#include "determinism/scripts/radar/gravidar_players/sites.h"
#include "determinism/scripts/radar/gravidar_players/status.h"
