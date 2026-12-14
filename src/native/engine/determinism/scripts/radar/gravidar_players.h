/* Gravidar players: every player's sector in every radar pass, as X4 does for player 1's.
 * X4 scans player 1's sector every pass and the others a tenth at a time, so ships near players 2..N looked
 * around ten times less often. Two jumps in Gravidar::Run rerun X4's block for the player's entry with each
 * view point's sector. Turn on: native_gate_gravidar_players (excluded: in sync, but +1.3 ms a step).
 * Also here: native_gate_gravidar_scanned (on, needs the 'shadow' overlap), the zone sort of scanned sectors.
 * History: docs/native/history/gravidar_players.md */

#ifndef X4MP_RUST_GRAVIDAR_PLAYERS /* the C module; Rust: src/native/rust/engine */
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

#include "determinism/scripts/radar/gravidar_players/types.h"

/* ---- State ---- */

static gplay_table gplay_state;
/* The sites: UI thread at arming and restore; any is Interlocked. */
static int gplay_installed, gplay_restored;
static volatile LONG gplay_any;
#include "determinism/scripts/radar/gravidar_players/c_shared.h"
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
#else
#include "determinism/scripts/radar/gravidar_players/rust.h"
#endif
