/* Gravidar wide: the radar's zone groups of each sector in a portable order for every radar pass.
 * X4 keeps a sector's zone groups sorted by the zones' memory addresses, and a station's unit sees only zones
 * checked before its own; a temporary zone lands where each PC's allocator put it, so contacts differed.
 * 'sort' permutes the groups into saved-ID order under the publish's locks and puts them back after the pass.
 * Turn on: native_gate_gravidar_wide = 'sort' (on in every session). true | 'wide' applies wide units after
 * the last pair check instead (changes play; in no session). Limits: failures stop the gate (150).
 * History: docs/native/history/gravidar_wide.md */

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
#ifndef GWIDE_OWN_PLATFORM
#define GWIDE_SCAN X4_RVA_GRAVIDAR_SCAN_SECTOR
#define GWIDE_SCAN_END X4_GRAVIDAR_SCAN_SECTOR_END
#define GWIDE_SITE 0x10b3cf1u      /* E8 -> GWIDE_APPLY with rcx = worker, rdx = group+0x20 */
#define GWIDE_APPLY 0x10b5410u     /* one list: slot 7 when due, the view flags, clear the sets */
#define GWIDE_APPLY_SIZE 0xa2u
/* scan up to the call */
#define GWIDE_HEAD_SHA "fe10e31b44ccd9f952273e360682eb255b0700e3a5ef5b93f51d5a35d8e1533c"
#define GWIDE_TAIL_SHA "9623e02e7227ac7908320e6bc55ee69f5ea106dc6631f92153d5e2604165418f" /* after the call */
#define GWIDE_APPLY_SHA "116607b743a7a7ed2c9e4cd7259ebda8b6b4754328bd699df484e786448e5d81"
#define GWIDE_WORKER X4_RVA_GRAVIDAR_INSTANCE
/* worker: sector entries {begin,end}, GWIDE_RECORD bytes each */
#define GWIDE_SECTORS X4_OFF_GRAVIDAR_SECTOR_LIST
#endif
#define GWIDE_RECORD X4_GRAVIDAR_SECTOR_ENTRY_SIZE
#define GWIDE_GROUP 0x58u
#define GWIDE_ENTRY X4_GRAVIDAR_SCAN_ENTRY_STRIDE
#define GWIDE_NEAR X4_OFF_GRAVIDAR_ZONE_GROUP_NEAR
#define GWIDE_WIDE X4_OFF_GRAVIDAR_ZONE_GROUP_WIDE
#define GWIDE_RECORDS_MAX 65536u
#define GWIDE_GROUPS_MAX 65536u
#define GWIDE_THUNK 992u
#define GWIDE_PENDING 1024u
#define GWIDE_STOP_REASON 150u
#ifndef GWIDE_OWN_PLATFORM
#define GWIDE_PUBLISH X4_RVA_GRAVIDAR_PUBLISH_RESULTS /* PublishResults: Update, buffer swap, kick the pass */
#define GWIDE_RUN X4_RVA_GRAVIDAR_RUN
#define GWIDE_LOWER_BOUND 0x10cae90u /* Update's group lookup: lower bound on the zone pointer */
#define GWIDE_LIST_LOCK X4_OFF_GRAVIDAR_SECTOR_LIST_LOCK /* worker: sector list lock (scan, Update) */
/* worker: ready lock; the kicked pass enters it at 0x10ae24c */
#define GWIDE_READY_LOCK X4_OFF_GRAVIDAR_READY_LOCK
#define GWIDE_READY X4_OFF_GRAVIDAR_IDLE
#endif
#define GWIDE_SORT_SECTORS 4096u
#define GWIDE_SORT_GROUPS 65536u
#define GWIDE_SORT_SCRATCH 4096u /* groups of one sector */
enum {
    GWIDE_MODE_OFF,
    GWIDE_MODE_WIDE,
    GWIDE_MODE_SORT
};
typedef void (*gwide_apply_fn)(void *, void *);
typedef void (*gwide_publish_fn)(void *, unsigned char);

/* ---- State ---- */

/* The switch: UI thread at arming; active is Interlocked. */
static int gwide_mode, gwide_armed, gwide_installed, gwide_restored;
static volatile LONG gwide_active;
static int32_t gwide_original_rel, gwide_patched_rel;
/* Gravidar thread only (inside one sector scan); the status reads counters. */
static void *gwide_lists[GWIDE_PENDING];
static unsigned gwide_indices[GWIDE_PENDING], gwide_pending, gwide_last;
static const unsigned char *gwide_record;
static uint64_t gwide_calls, gwide_kept, gwide_entries, gwide_flushes, gwide_direct, gwide_max, gwide_late;
static volatile LONG64 gwide_failures;
static const char *gwide_stage = "idle";
static gwide_apply_fn gwide_apply_override; /* tests only */

#include "determinism/scripts/radar/gravidar_wide/entries.h"
#include "determinism/scripts/radar/gravidar_wide/wide.h"
#include "determinism/scripts/radar/gravidar_wide/order.h"
#include "determinism/scripts/radar/gravidar_wide/plans.h"
#include "determinism/scripts/radar/gravidar_wide/entry.h"
#include "determinism/scripts/radar/gravidar_wide/publish.h"
#include "determinism/scripts/radar/gravidar_wide/install.h"
