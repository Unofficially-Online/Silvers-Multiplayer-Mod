/* Region camera, its parts in include order, with the modules it includes between them (field_scan.h,
 * mining_near.h, traffic_rows.h, quiet_cells.h, view_scenes.h). A part in Rust keeps its C inside its
 * file under #ifndef X4MP_RUST_REGION_CAMERA. Included by determinism/attention/region_camera.h after its
 * switch. */

#ifndef X4MP_RUST_REGION_CAMERA
/* Region camera, here: the stand-in blocks on the page (manager, shadow universe, cameras) per stand-in. */

static const unsigned rc_k_manager[VIEW_MAX] = {RC_MANAGER,    RC_MANAGER2,   0x300u,        0x5000u,
                                                RC_K_BLOCK(4), RC_K_BLOCK(5), RC_K_BLOCK(6), RC_K_BLOCK(7)},
                      rc_k_shadow[VIEW_MAX] = {RC_SHADOW,
                                               RC_SHADOW2,
                                               0xc00u,
                                               0x5400u,
                                               RC_K_BLOCK(4) + 0x400u,
                                               RC_K_BLOCK(5) + 0x400u,
                                               RC_K_BLOCK(6) + 0x400u,
                                               RC_K_BLOCK(7) + 0x400u},
                      rc_k_cameras[VIEW_MAX] = {RC_CAMERAS,
                                                RC_CAMERAS2,
                                                0x6000u,
                                                0x8000u,
                                                RC_K_BLOCK(4) + 0x1000u,
                                                RC_K_BLOCK(5) + 0x1000u,
                                                RC_K_BLOCK(6) + 0x1000u,
                                                RC_K_BLOCK(7) + 0x1000u};
#endif
#include "determinism/attention/region_camera/fields/addresses.h"
#include "determinism/attention/field_scan.h"
#include "determinism/attention/region_camera/sites.h"
/* Region camera, here: the state every part shares (the page, the patch states, the view points' sectors,
 * the pick rows, the counters); while the region camera is Rust: its state.rs PARTS and PICK_RING. */
#ifndef X4MP_RUST_REGION_CAMERA
static int rc_mode, rc_installed, rc_restored, rc_patched;
static unsigned rc_armed_groups, rc_installed_groups;
static unsigned char *rc_page, *rc_stubs;
static unsigned char rc_site_done[RC_SITES], rc_call_done[RC_CALLS], rc_jump_done[RC_JUMPS];
static unsigned rc_stop = RC_STOP_REASON; /* the stop reason of the last failure: 165, or a group's own */
static unsigned rc_next; /* the stand-in camera written by the next update */
static unsigned rc_next2; /* the same for viewpoint 2 */
static void *volatile rc_vp2_zone,
        *volatile rc_vp2_sector; /* viewpoint 2's class-0x6d and class-0x58 ancestors */
static uint64_t rc_vp2_id, rc_vp2_key, rc_vp2_updates, rc_uncovered_ticks;
static unsigned rc_uncovered_now; /* latched view points in neither stand-in's sector */
static void *volatile rc_view_zone,
        *volatile rc_view_sector; /* the viewpoint's class-0x6d and class-0xf ancestors (itself included) */
static void *volatile rc_view_sector58,
        *volatile rc_vp2_cluster; /* viewpoint 1's class-0x58 (Sector), viewpoint 2's class-0xf (Cluster) */
static int rc_policy; /* native_gate_viewpoint_policy armed: the traffic/highway sites take the thunk form */
static volatile LONG64 rc_picks, rc_picks_two, rc_hw_others_set, rc_hw_others_asked;
static volatile LONG64 rc_site_picks[RC_SITES];
static rc_pick_row_t rc_pick_ring[RC_PICK_ROWS];
static volatile LONG64 rc_pick_rows;
static unsigned rc_pick_rows_ticks;
/* 0: rows for ticks 1..ticks; else for from..from+ticks (a window late in a session, a joiner's handover) */
static uint64_t rc_pick_rows_from;
static uint64_t rc_updates, rc_native_frames, rc_viewpoint_id, rc_viewpoint_key,
        rc_tick = UINT64_MAX, rc_install_tick, rc_install_waits;
static volatile LONG64 rc_stub_calls[RC_CALLS];
static volatile LONG64 rc_context_skipped; /* SetParent's context call with a stand-in and no live camera */
static rc_context_fn rc_context_native; /* tests only: replaces image+0x97dff0 */
static volatile LONG64 rc_failures;
static const char *rc_stage = "idle";
#endif
#include "determinism/attention/region_camera/site_states.h"
#include "determinism/attention/region_camera/world.h"
#include "determinism/attention/region_camera/answers.h"
#include "determinism/attention/region_camera/policy.h"
#include "determinism/attention/region_camera/poses.h"
#include "determinism/attention/region_camera/region_sim.h"
#include "determinism/attention/region_camera/traffic_policy.h"
#include "determinism/attention/region_camera/shape.h"
/* mining: 0x7884a0's camera test from the latched view points. */
#include "determinism/attention/mining_near.h"
#include "determinism/attention/region_camera/mining_speed.h"
#include "determinism/attention/traffic_rows.h"
#include "determinism/attention/traffic_keep.h"
#include "determinism/attention/region_camera/near.h"
#include "determinism/attention/region_camera/highway.h"
#include "determinism/attention/region_camera/thunks.h"
#include "determinism/attention/region_camera/fill.h"
#include "determinism/attention/region_camera/views.h"
#include "determinism/attention/region_camera/stores.h"
#include "determinism/attention/quiet_cells.h"
#include "determinism/attention/region_camera/store_passes.h"
#include "determinism/attention/view_scenes.h"
#include "determinism/attention/region_camera/install.h"
#include "determinism/attention/region_camera/frame.h"
#include "determinism/attention/region_camera/check.h"
#include "determinism/attention/region_camera/status.h"
