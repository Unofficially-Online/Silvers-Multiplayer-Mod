/* Hybrid sectors (slice H1, under test): the client whose player is in a sector owns it, in full detail.
 * The other clients run that sector without that player's view; the owner sends its movers' poses as records.
 * Use it to test the split: members, records, their apply, a census split and private slots; no handover yet.
 * Turn on: native_gate_hybrid = {owners = {k, ...}, tick = T, poses = P}; off by default (D.DIAGNOSTIC).
 * Limits: an owner leaving its sector or another player entering it stops the gate, stop reason 187.
 * History: docs/native/history/hybrid.md */

/* How it works.
 * From the latch of tick T, sector S_k holding slot k's ship is owned by client k. Client k evaluates S_k's
 * objects with its own ship as a view point too; the other clients leave slot k out of their latched list.
 * The owner sends a record of its movers' quantized poses (input kind HYB_KIND) every frame; every client
 * checks the admitted records alike, and the non-owners keep them as proxies for status only. The census
 * puts the outside items into their own roots. Reads only: no patch, no hook. */

/* Entry points (callers in core/gate.c unless named; the lua_* ones in hybrid/hybrid_lua.h).
 *   hyb_arm(owned, tick, poses), hyb_back_arm(tick)   lua_hybrid, lua_hybrid_back: before the first frame
 *   hyb_latch_begin, hyb_latch_skip, hyb_latch_own, hyb_view_index_set, hyb_latch_check
 *                                the view points' latch (view_points/latch.h), under view_lock
 *   hyb_point_counts(i, object)  the view points' evaluation (view_points/evaluate.h), under view_lock
 *   hyb_frame(tick)              lua_hybrid_frame, after the latch of every admitted frame
 *   hyb_proposal_text, hyb_apply_text    lua_hybrid_proposal, lua_hybrid_apply: the record and its receipt
 *   hyb_census_text(tick)        lua_hybrid_census, after a census capture (hyb_census_item from the capture)
 *   hyb_slot_private(slot)       lua_hybrid_private; players/input/pilot_aim.h, pilot_stock.h; pilot_fire.h
 *   hyb_inside(object)           lua_hybrid_inside; region_camera.h's rc_mining_near
 *   hyb_check()                  gate_tick_body, every gate tick while armed: false stops with 187
 *   hyb_status(out, size)        lua_hybrid_status: the HYBRID status row */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_hybrid       test only: {owners = {k, ...}, tick = T, poses = P}; off by default
 *   native_gate_hybrid_back  test only: the tick B at which every slot is a view point again
 * Stop reason HYB_STOP_REASON; why= in the status row names the failure. */

/* Parts, in determinism/attention/hybrid/, in include order (each needs only the ones above it):
 *   split.h    the owners, the split latch and the boundary
 *   members.h  the member table and the movers' poses
 *   record.h   the owner's record: quantized poses and their digest
 *   apply.h    the admitted records' check, the receipt and the proxies
 *   census.h   the census's outside and inside roots
 *   arm.h      arm, the way back and the status row */

#include "core/sha256.h"

/* ---- X4's code and data (9.00 addresses), and the record's sizes ---- */

#define HYB_STOP_REASON 187u
#define HYB_SECTOR_CLASS 0x58
#define HYB_SLOTS VIEW_MAX
#define HYB_MEMBERS 65536u
#define HYB_KIND 0x59u
#define HYB_VERSION 1u
#define HYB_HEADER 25u
#define HYB_ENTRY 36u
#define HYB_POSES_MAX 5u              /* 25 + 5 x 36 = 205 of the blob's 240 bytes */
#define HYB_RECORD_MAX (HYB_HEADER + HYB_POSES_MAX * HYB_ENTRY)
#define HYB_GRACE 16u                 /* ticks after T before a missing record counts (delay + lookahead) */
/* NavigationController vtable RVA (the census' motion domain) */
#define HYB_NAV_KIND X4_RVA_NAVIGATION_CONTROLLER_VTABLE
#define HYB_BANK X4_RVA_PATHING_MANAGER_STATE_BUFFER_INDEX_READ /* the pathing state's current index */
#define HYB_GETTER_A 0x10ba20u
#define HYB_GETTER_B 0x46ff70u
#define HYB_MAP X4_RVA_UNIVERSE_ID_MAP
#define HYB_FIND X4_RVA_UNIVERSE_ID_MAP_FIND
#define HYB_DOMAIN 0x4859425249443131ULL /* "HYBRID11" */

/* ---- State ---- */

typedef struct {
    uint64_t key, runtime;
    unsigned char *object;
    unsigned char sector, mover, gone, proxied;
    uint32_t published, parent;
    int32_t position[3];
} hyb_member;
typedef struct {
    double p[3], r[9], v[3];
    uint32_t parent;
    int velocity;
} hyb_pose;
typedef void *(*hyb_find_fn)(void *, uint64_t, unsigned);
static int hyb_armed, hyb_active, hyb_scanned;
static unsigned hyb_owned, hyb_local, hyb_poses;
static uint64_t hyb_tick, hyb_started;
/* The way back (test, native_gate_hybrid_back = B): from the latch of tick B every slot is a view point
 * again; the records, the census' outside roots and the private slots go on. */
static uint64_t hyb_back;
static int hyb_joined;
static int hyb_back_arm(double tick);
static unsigned char *hyb_sector[HYB_SLOTS];
static uint64_t hyb_sector_runtime[HYB_SLOTS], hyb_sector_key[HYB_SLOTS];
static int hyb_view_index = -1; /* this client's owned point in the latched list, -1 none */
static void hyb_view_index_set(int index) {
    hyb_view_index = index;
}
static hyb_member *hyb_members, *hyb_next;
static unsigned hyb_member_count, hyb_next_count;
static volatile LONG64 hyb_failures;
static const char *hyb_why = "none";
static hyb_find_fn hyb_find_override; /* tests; NULL: the native find */
/* Counters (status). */
static volatile LONG64 hyb_eval_inside, hyb_eval_outside;
static uint64_t hyb_scan_us, hyb_frame_us, hyb_frame_us_max, hyb_rebuilds, hyb_entered, hyb_left,
        hyb_member_overflow;
static uint64_t hyb_built, hyb_proposed, hyb_squeezed, hyb_bytes_sum, hyb_bytes_max, hyb_entries_out,
        hyb_pose_misses;
static unsigned hyb_movers_live, hyb_movers_own;
static uint64_t hyb_digest, hyb_cursor_key;
static unsigned char hyb_record[HYB_RECORD_MAX];
static unsigned hyb_record_entries;
static uint64_t hyb_record_tick = UINT64_MAX, hyb_proposal_tick = UINT64_MAX;
static char hyb_proposal_hex[2 * HYB_RECORD_MAX + 1];
static uint64_t hyb_last_state[HYB_SLOTS], hyb_records_in[HYB_SLOTS], hyb_entries_in, hyb_missing,
        hyb_applied_tick;
static uint64_t hyb_proxy_hits, hyb_proxy_unknown, hyb_proxy_parent, hyb_proxy_unread, hyb_err_n;
static double hyb_err_sum, hyb_err_max;
/* Census. */
static uint64_t hyb_cen_tick = UINT64_MAX, hyb_cen_outside, hyb_cen_inside, hyb_cen_absent, hyb_cen_captures;
static lockstep_sha256_ctx hyb_cen_roots[4], hyb_cen_inner;
static char hyb_cen_state[400], hyb_cen_summary[640];

#include "determinism/attention/hybrid/split.h"
#include "determinism/attention/hybrid/members.h"
#include "determinism/attention/hybrid/record.h"
#include "determinism/attention/hybrid/apply.h"
#include "determinism/attention/hybrid/census.h"
#include "determinism/attention/hybrid/arm.h"
