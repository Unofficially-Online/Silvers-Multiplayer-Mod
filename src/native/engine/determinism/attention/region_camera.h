/* Region camera: the camera-centred parts of X4's simulation follow the players' ships, the same on every PC.
 * X4 builds asteroids, mass traffic, effects, highway frames and physics scenes around the local camera.
 * Here those reads see stand-in cameras at the latched view points, so every PC builds the same world.
 * Use it in every multiplayer session; a group armed alone shows whether one camera read splits the world.
 * Turn on: native_gate_region_camera = 'sim' and the group switches listed below; all on in every session.
 * Limits: AI mining's region search reads X4's own store only. A hot joiner's extra stores start empty.
 * History: docs/native/history/region_camera.md */

/* How it works.
 * A private page near X4's image holds stand-in cutscene managers, shadow universes and stand-in cameras.
 * X4's loads of the cutscene manager and of g_Universe at the listed sites read that page, and the listed
 * calls go through stubs that answer for the stand-ins. Each admitted step sets one stand-in camera per
 * sector with a player (view point 1, view point 2, then up to six more); the policy hands each object its
 * own sector's stand-in. A group is armed alone and written at the first gate tick that finds its passes
 * parked; X4's bytes go back at the stop. */

/* Entry points (callers in core/gate.c unless named; the lua_* ones in region_camera/region_camera_lua.h).
 *   rc_arm(group)                    lua_region_camera, before the first admitted frame: pins, pages
 *   rc_standins_arm(n)               lua_region_camera_standins: up to n stand-ins
 *   rc_pick_rows_arm, rc_hw_rows_arm lua_region_camera_policy_rows / _highway_rows (diagnostic)
 *   rc_frame(tick)                   lua_region_camera_frame, step slot 6 after the view points latch
 *   rc_frame_body(tick, 0)           session/join/join_passes.h: a joiner's stand-ins at its admission
 *   rc_join_install(tick)            session/join/join_passes.h: a joiner's sites at its admission
 *   rc_join_point(tick)              every gate tick after mt_join, until every armed group is in
 *   rc_check(), rc_stop_reason()     the check turn: every site still ours, else the group's stop reason
 *   rc_owned()                       the gate's checks of which code bytes are ours
 *   rc_restore()                     at the stop: X4's bytes back
 *   rc_status(out, size)             lua_region_camera_status: the REGION_CAMERA status row
 *   rc_effect_row, rc_pick_row, rc_hw_row  the probe's row cursors (diagnostic)
 *   rc_teardown_watch()              presentation/render/render_midstep.h: a teardown seen during a frame
 *   rc_pose_latch(worker, running)   determinism/physics/mass_traffic.h, join_passes.h: poses for passes
 *   rc_read_original(rva, copy, n)   mass_traffic.h, players/on_foot/pilot_foot_slots.h: X4's bytes
 *   rc_ancestor(object, class)       body_look.h, gravidar_players.h, view_scenes.h, traffic_rows.h
 *   rc_shape_keys, rc_shape_key_first  session/join/join.h: the join's shape reset
 *   called by X4                     the call stubs, policy thunks and jump thunks, on X4's threads */

/* Switches (session defaults: tools/dev/native_gate_defaults.lua); each arms one group.
 *   native_gate_region_camera        'sim' (default; also arms region_sim) | 'view'
 *   native_gate_region_fields        'view' (default): the fields group
 *   native_gate_mass_traffic_camera  'view' (default): the traffic group
 *   native_gate_effect_camera        'view' (default): the effects group
 *   native_gate_highway_camera       'view' (default): the highway group
 *   native_gate_physics_scenes       'viewpoints' (default): the scenes group
 *   native_gate_camera_context       'view' (default): the context group
 *   native_gate_viewpoint_policy     'sector' (default); native_gate_viewpoint_standins = 2..8 (default 8)
 *   native_gate_shape_refresh        'view' (default)
 *   native_gate_mining_camera        'view' (default); native_gate_xs_camera = 'view' (default)
 *   native_gate_highway_speed        'key' (default)
 *   native_gate_sound_rng            'split' (default)
 *   native_gate_field_fill           'views' (default) | 'view' | 'block'
 *   native_gate_field_stores         on (default); native_gate_region_reader on (default)
 *   native_gate_effect_views         on (default)
 *   native_gate_view_scenes, native_gate_traffic_views: their modules (view_scenes.h, traffic_rows.h)
 *   native_gate_field_scan, native_gate_quiet_cells: their modules (field_scan.h, quiet_cells.h)
 *   diagnostic, off by default: native_gate_effect_rows, native_gate_viewpoint_policy_rows,
 *     native_gate_camera_probe, native_gate_highway_rows
 * Stop reasons: RC_STOP_REASON for every group without its own; RC_MINING_STOP, RC_XS_STOP, RC_PROBE_STOP,
 * RC_HIGHWAY_ROWS_STOP. */

/* Parts, in include order (each needs only the ones above it):
 *   determinism/attention/region_camera/addresses.h           the fields work's 9.00 addresses
 *   determinism/attention/field_scan.h                        own module
 *   determinism/attention/region_camera/sites.h               the patch sites: loads, calls, jumps
 *   determinism/attention/region_camera/pins.h                the pins of X4's code, per group
 *   (the shared state, here in the umbrella)
 *   determinism/attention/region_camera/site_states.h         sites' states, the page's slots, the pin check
 *   determinism/attention/region_camera/world.h               the world going; stand-ins as read
 *   determinism/attention/region_camera/answers.h             the stand-ins' answers behind the stubs
 *   determinism/attention/region_camera/policy.h              the policy's stand-in per object
 *   determinism/attention/region_camera/poses.h               transforms and the pose copy
 *   determinism/attention/region_camera/region_sim.h          region 'sim' and region_sim
 *   determinism/attention/region_camera/traffic_policy.h      the policy's mass traffic calls
 *   determinism/attention/region_camera/shape.h               shape refresh and sound_rng
 *   determinism/attention/mining_near.h                       own module
 *   determinism/attention/region_camera/mining_speed.h        mining near; highway speed seeds
 *   determinism/attention/traffic_rows.h                      own module
 *   determinism/attention/region_camera/near.h                jump thunks, XS detail, camera probe
 *   determinism/attention/region_camera/highway.h             highway rows and every player's frame
 *   determinism/attention/region_camera/thunks.h              the policy thunks, rc_ancestor
 *   determinism/attention/region_camera/fill.h                field_fill
 *   determinism/attention/region_camera/views.h               effect_views, field_fill 'views'
 *   determinism/attention/region_camera/stores.h              field_stores, region_reader
 *   determinism/attention/quiet_cells.h                       own module
 *   determinism/attention/region_camera/store_passes.h        the stores' passes
 *   determinism/attention/view_scenes.h                       own module
 *   determinism/attention/region_camera/install.h             patches, stubs, unwind entries
 *   determinism/attention/region_camera/frame.h               arm, each frame, the join
 *   determinism/attention/region_camera/check.h               ownership, check, restore
 *   determinism/attention/region_camera/status.h              the status row */

/* ---- Shared: the page, the stop reasons, the groups ---- */

#define RC_CUTSCENE 0x3d19900u
#define RC_UNIVERSE 0x3d198f8u
#define RC_PAGE_SIZE 0x16000u /* 0xa000 for stand-ins 0..3, 0x3000 for each of 4..7 (RC_K_BLOCK) */
#define RC_STUB_SIZE 0x2000u
#define RC_STOP_REASON 165u /* every group without its own (docs/LOCKSTEP-REGISTRY.txt) */
#define RC_MANAGER 0x100u /* stand-in cutscene manager on the page; +0xb0 its camera */
#define RC_SHADOW 0x400u /* shadow universe; +0x230 the viewpoint, +0x3d0 the stand-in camera */
#define RC_CAMERAS 0x1000u /* two stand-in cameras, RC_CAMERA_SIZE apart */
#define RC_MANAGER2 0x200u /* second stand-in manager (scenes); +0xb0 the viewpoint-2 camera */
#define RC_CAMERAS2 0x3000u /* two stand-in cameras at viewpoint 2 */
#define RC_CAMERA_SIZE 0x1000u
#define RC_SHADOW2 0x800u /* second shadow universe; +0x230 viewpoint 2, +0x3d0 its stand-in camera */
/* Stand-ins by index k: 0 view point 1, 1 view point 2, 2..7 the first view point of a third to an eighth
 * sector (native_gate_viewpoint_standins): their manager (+0xb0 the camera), shadow universe (+0x230, +0x3d0)
 * and camera pair. 0..3 keep their places in the first 0xa000 bytes; 4..7 (more than four players) follow,
 * RC_K_BLOCK(k): the manager at +0, the shadow universe at +0x400 and the two cameras at +0x1000. */
#define RC_K_BLOCK(k) (0xa000u + ((k) - 4u) * 0x3000u)
_Static_assert(VIEW_MAX == 8u && RC_K_BLOCK(VIEW_MAX) == RC_PAGE_SIZE, "one stand-in per view point");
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
/* policy thunks on the stub page, RC_THUNK_SIZE apart, after the calls' 0x20 bytes each */
#define RC_THUNKS 0x900u
#define RC_JUMP_STUBS 0x1000u /* jump thunks (rc_jumps) on the stub page, 0x80 apart */
#define RC_MINING_STOP 166u
#define RC_XS_STOP 167u
#define RC_PROBE_STOP 168u
#define RC_HIGHWAY_ROWS_STOP 169u
#define RC_THUNK_SIZE 0xa0u
#define RC_BANK 0x2b0u
#define RC_INSTALL_WAITS 600u
enum {
    RC_OFF,
    RC_VIEW
};
enum {
    RC_REGION,
    RC_FIELDS,
    RC_TRAFFIC,
    RC_EFFECTS,
    RC_EFFECT_ROWS,
    RC_HIGHWAY,
    RC_SCENES,
    RC_CONTEXT,
    RC_POLICY,
    RC_SHAPE_REFRESH,
    RC_MINING,
    RC_XS,
    RC_PROBE,
    RC_HIGHWAY_ROWS,
    RC_HIGHWAY_SPEED,
    RC_SOUND,
    RC_VIEW_SCENES,
    RC_FIELD_FILL,
    RC_TRAFFIC_VIEWS,
    RC_TRAFFIC_ROWS,
    RC_TRAFFIC_PASS,
    RC_FIELD_STORES,
    RC_REGION_SIM,
    RC_EFFECT_VIEWS,
    RC_FIELD_SCAN,
    RC_QUIET_CELLS,
    RC_GROUPS
};
#include "determinism/attention/region_camera/addresses.h"
#include "determinism/attention/field_scan.h"
#include "determinism/attention/region_camera/sites.h"
#include "determinism/attention/region_camera/pins.h"

/* ---- Shared state (sized by the tables above) ---- */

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
#define RC_PICK_ROWS 65536u
typedef struct {
    uint64_t tick, key, runtime;
    uint32_t site, a, b, pend;
    unsigned char two, mover, has_pos, has_ab;
    float pos[3];
} rc_pick_row_t;
static rc_pick_row_t rc_pick_ring[RC_PICK_ROWS];
static volatile LONG64 rc_pick_rows;
static unsigned rc_pick_rows_ticks;
/* 0: rows for ticks 1..ticks; else for from..from+ticks (a window late in a session, a joiner's handover) */
static uint64_t rc_pick_rows_from;
static uint64_t rc_updates, rc_native_frames, rc_viewpoint_id, rc_viewpoint_key,
        rc_tick = UINT64_MAX, rc_install_tick, rc_install_waits;
static volatile LONG64 rc_stub_calls[RC_CALLS];
static volatile LONG64 rc_context_skipped; /* SetParent's context call with a stand-in and no live camera */
typedef void (*rc_context_fn)(void *, void *, void *);
static rc_context_fn rc_context_native; /* tests only: replaces image+0x97dff0 */
static volatile LONG64 rc_failures;
static const char *rc_stage = "idle";
typedef char (*rc_is_class_fn)(void *, int);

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
