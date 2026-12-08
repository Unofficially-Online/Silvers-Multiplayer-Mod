/* Traffic rows: mass traffic for every player's view, from the simulation, and rows of who queues ships.
 * X4's render pass queues and places traffic ships for what one client draws; this pass does it per player.
 * At a join every client restarts the zones' traffic in the same tick, as the session had it on.
 * Turn on: native_gate_traffic_views = 'view' arms it; on in every session. native_gate_traffic_rows: rows.
 * Limits: a zone a client renders but no pass visits, below attention 8 in the simulation, is not covered.
 * History: docs/native/history/traffic_rows.md */

/* How it works.
 * Two groups of the region camera, whose call stubs lead here. The pass (tp_): at Zone::Move's ready check,
 * X4's render-pass traffic update runs once for every view point in the zone's sector, with a view the gate
 * builds; its relative transforms come from the simulation, its draws are skipped. The render pass's own
 * writes are skipped in 'view'. The join's restart marks every active traffic object at one tick, and a
 * joiner switches on what the session had on. The queue rows (tq_) are diagnostic. */

/* Entry points (called by X4 through the region camera's stubs unless named).
 *   tq_check(network, zone)      Zone::Move's ready check: restart, quiet window, X4's check, the pass
 *   tq_sim, tq_late, tq_tracked, tq_arrive        Zone::Move's and the render pass's queues (rows)
 *   tp_relative_a/b/c, tp_place_a/b, tp_filter_call, tp_draw   the render pass's calls, routed
 *   tq_early_stub_bytes, tp_hook_stub_bytes      region_camera.h's stub builder, at install
 *   tp_build_dump, tp_thread_word                region_camera.h's activation (rows)
 *   tq_reset(), tp_reset()       region_camera.h's arm
 *   tp_mode                      set by lua_region_camera (region_camera/region_camera_lua.h)
 *   tp_rebuild_tick              set by session/join/join.h at the join's boundary after T+1
 *   tp_active_state, tp_active_restore            session/join/join_lua.h: the saver's notes, the joiner's
 *   tp_status(out, size)         the region camera's row (traffic_pass=) and gate.traffic_pass_status */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua).
 *   native_gate_traffic_views          'view' (default): the pass writes; 'observe' | 'block'
 *   native_gate_traffic_rows           diagnostic: the queue rows
 *   native_gate_viewpoint_policy_rows  diagnostic: where the rows go
 * No stop reason of its own (the region camera's). */

/* Parts, in determinism/attention/traffic_rows/, in include order (each needs only the ones above it):
 *   queue.h          queue rows (diagnostic) and the network walk
 *   pass.h           the pass over every view point, with its join watch
 *   restart.h        a join's traffic restart and the ready check
 *   render_queues.h  the render pass's queues
 *   switch_rows.h    what a switch-on built (rows, diagnostic)
 *   routed.h         the render pass's calls, routed
 *   status.h         the traffic_pass= status value */

/* ---- X4's code, and the region camera's call slots of these groups ---- */

/* 0x834c95 in Zone::Move: 0x82d680(network, zone) */
#define TQ_SIM_CALL 44u
#define TQ_CHECK_CALL 45u /* 0x834ca9 in Zone::Move: 0x831390(network), rdx = zone (r14) */
#define TQ_LATE_CALL 46u /* 0x8ac5af in 0x8aba40: 0x91eec0(tree, out, record) */
/* 0x8be72a in 0x8be450: GetTransformRelativeTo 0x3db8a0(ship, out, time, space, 0) */
#define TQ_ARRIVE_CALL 55u
#define TQ_EARLY_SITE 0x8abf2du
#define TQ_EARLY_TRACKED 0x8abf46u
#define TQ_EARLY_UNTRACKED 0x8abf34u
#define TQ_TABLE 4096u
#define TP_RELATIVE_CALL 47u /* 47, 48, 49: 0x8abbb4, 0x8ac0da, 0x8ac6a3 in 0x8aba40: 0x3dde10 */
#define TP_PLACE_CALL 50u /* 50, 51: 0x8ac354, 0x8ac8fc: 0x6e59b0 */
#define TP_FILTER_CALL 52u /* 0x8ac642: 0x8c0180 */
#define TP_DRAW_CALL 53u /* 0x8acc2c: 0xfb36d0 */
#define TP_TRAFFIC 0x82f1e0u
#define TP_HOOK_SITE 0x8abd6fu /* movaps xmm2,xmm12; mov rdx,rsi; then call [rax+0x80] at 0x8abd76 */
#define TP_HOOK_CALL 0x8abd76u
#define TP_HOOK_AFTER 0x8abd7cu

/* ---- The pass's state ---- */

enum {
    TP_OFF,
    TP_OBSERVE,
    TP_VIEW
};
static int tp_mode;
static volatile DWORD tp_thread; /* the thread inside the pass's own 0x82f1e0 call, else 0 */
/* The same in 'observe' only: the hook thunk skips the slot-16 hook for it. */
static volatile DWORD tp_hook_thread;
typedef struct {
    void *slot[0x13];
} tp_view_t;
static __declspec(align(16)) unsigned char tp_eyes[VIEW_MAX][0x90];
static tp_view_t tp_views[VIEW_MAX];
static volatile LONG64 tp_zones, tp_calls, tp_late[2], tp_early[2], tp_place[2], tp_place_skipped,
        tp_filter[2], tp_filter_skipped, tp_draw_skipped, tp_relative, tp_grown;
typedef void (*tp_traffic_fn)(void *, void *, void *);
typedef void *(*tp_relative_fn)(void *, float *, void *, unsigned char);
typedef void (*tp_place_fn)(void *, void *, void *, void *);
typedef void *(*tp_filter_fn)(void *, void *, double, double, double, void *);
typedef void (*tp_draw_fn)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
/* tests only: replace the native functions */
static tp_traffic_fn tp_traffic_native;
static tp_relative_fn tp_relative_native;
static tp_place_fn tp_place_native;
static tp_filter_fn tp_filter_native;
static tp_draw_fn tp_draw_native;
static int tp_ours(void) {
    const DWORD t = tp_thread;
    return t && t == GetCurrentThreadId();
}
/* What a writing call skips: ours in 'observe', the render pass's in 'view'. */
static int tp_skip(int ours) {
    return ours ? tp_mode == TP_OBSERVE : tp_mode == TP_VIEW;
}
static void tp_reset(void) {
    tp_mode = TP_OFF;
    tp_thread = tp_hook_thread = 0;
    tp_zones = tp_calls = tp_place_skipped = tp_filter_skipped = tp_draw_skipped = tp_relative = tp_grown = 0;
    for (unsigned k = 0; k < 2; k++) {
        tp_late[k] = tp_early[k] = tp_place[k] = tp_filter[k] = 0;
    }
}

#include "determinism/attention/traffic_rows/queue.h"
#include "determinism/attention/traffic_rows/pass.h"
#include "determinism/attention/traffic_rows/restart.h"
#include "determinism/attention/traffic_rows/render_queues.h"
#include "determinism/attention/traffic_rows/switch_rows.h"
#include "determinism/attention/traffic_rows/routed.h"
#include "determinism/attention/traffic_rows/status.h"
