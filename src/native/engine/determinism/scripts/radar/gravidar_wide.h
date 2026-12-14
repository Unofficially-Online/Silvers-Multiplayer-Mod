/* Gravidar wide: the radar's zone groups of each sector in a portable order for every radar pass.
 * X4 keeps a sector's zone groups sorted by the zones' memory addresses, and a station's unit sees only zones
 * checked before its own; a temporary zone lands where each PC's allocator put it, so contacts differed.
 * 'sort' permutes the groups into saved-ID order under the publish's locks and puts them back after the pass.
 * Turn on: native_gate_gravidar_wide = 'sort' (on in every session). true | 'wide' applies wide units after
 * the last pair check instead (changes play; in no session). Limits: failures stop the gate (150).
 * History: docs/native/history/gravidar_wide.md */

#ifndef X4MP_RUST_GRAVIDAR_WIDE /* the C module; Rust: src/native/rust/engine */
/* How it works ('sort').
 * The gated publish runs with the worker's ready lock held, so the pass it kicks waits. Under the list lock
 * every sector entry's zone groups are permuted into portable order (saved ID < created ID < runtime ID) and
 * their neighbour indices remapped. After the pass has joined, the settle puts the address order back before
 * anything else looks a group up by address. Each sector entry keeps its plan, so an unchanged sector costs
 * one guarded read of its zones. */

/* Entry points (callers in core/gate.c unless named).
 * The gate.* methods are in determinism/scripts/radar/gravidar_wide/gravidar_wide_lua.h.
 *   gwide_arm(mode, gated)        lua_gravidar_wide, UI thread before the first admitted frame
 *   gwide_publish(worker, reset)  wraps the gated publish (gwide_inner) in 'sort', MoveWorker
 *   gwide_settle()                MoveWorker after the Gravidar join, before the AI schedule's settle
 *   gwide_apply(worker, list)     called by X4 at the scan's wide-list apply ('wide' only)
 *   gwide_check()                 every main-thread tick, else stop GWIDE_STOP_REASON
 *   gwide_restore()               at the stop
 *   gwide_status(out, cap)        the GRAVIDAR_WIDE row
 *   gwide_plan_on                 written by lua_gravidar_wide_plans (native_gate_gravidar_plans)
 *   gwide_scan_marks              set by gravidar_players.h's gscan_arm (native_gate_gravidar_scanned)
 *   gwide_vector, gwide_entry_home, GWIDE_*   gravidar_posts.h
 * The Linux gate (linux/gate_gravidar_wide.h) ports 'sort': it defines GWIDE_OWN_PLATFORM and its facts. */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_gravidar_wide    'sort' (default; needs native_gate_radar_serial and the world identities)
 *                                | true or 'wide' (changes play; in no session)
 *   native_gate_gravidar_plans   default on in the gate: false plans every sector anew (a measurement)
 * Stop: GWIDE_STOP_REASON (150). */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/scripts/radar/gravidar_wide/entries.h  sector entries and their zone groups
 *   determinism/scripts/radar/gravidar_wide/wide.h     'wide': kept lists applied after the last pair check; pins
 *   determinism/scripts/radar/gravidar_wide/order.h    'sort': the portable order
 *   determinism/scripts/radar/gravidar_wide/plans.h    'sort': plans kept per sector entry
 *   determinism/scripts/radar/gravidar_wide/entry.h    'sort': one sector entry permuted
 *   determinism/scripts/radar/gravidar_wide/publish.h  'sort': the publish and the settle
 *   determinism/scripts/radar/gravidar_wide/install.h  arming, check, restore, status row */

/* ---- Constants and platform facts ---- */

/* The Linux gate (linux/gate_gravidar_wide.h) ports 'sort' and defines these for its executable. */
#include "determinism/scripts/radar/gravidar_wide/types.h"

#include "determinism/scripts/radar/gravidar_wide/c_shared.h"

#include "determinism/scripts/radar/gravidar_wide/entries.h"
#include "determinism/scripts/radar/gravidar_wide/wide.h"
#include "determinism/scripts/radar/gravidar_wide/order.h"
#include "determinism/scripts/radar/gravidar_wide/plans.h"
#include "determinism/scripts/radar/gravidar_wide/entry.h"
#include "determinism/scripts/radar/gravidar_wide/publish.h"
#include "determinism/scripts/radar/gravidar_wide/install.h"
#else
#include "determinism/scripts/radar/gravidar_wide/rust.h"
#endif
