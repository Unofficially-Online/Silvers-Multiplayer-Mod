/* Region camera: the camera-centred parts of X4's simulation follow the players' ships, the same on every PC.
 * X4 builds asteroids, mass traffic, effects, highway frames and physics scenes around the local camera.
 * Here those reads see stand-in cameras at the latched view points, so every PC builds the same world.
 * Use it in every multiplayer session; a group armed alone shows whether one camera read splits the world.
 * Turn on: native_gate_region_camera = 'sim' and the group switches listed below; all on in every session.
 * Limits: AI mining's region search reads X4's own store only. A hot joiner's extra stores start empty.
 * History: docs/native/history/region_camera.md */

#ifndef X4MP_RUST_REGION_CAMERA /* the C module; Rust: src/native/rust/engine */
/* How it works.
 * A private page near X4's image holds stand-in cutscene managers, shadow universes and stand-in cameras.
 * X4's loads of the cutscene manager and of g_Universe at the listed sites read that page, and the listed
 * calls go through stubs that answer for the stand-ins. Each admitted step sets one stand-in camera per
 * sector with a player (view point 1, view point 2, then up to six more); the policy hands each object its
 * own sector's stand-in. A group is armed alone and written at the first gate tick that finds its passes
 * parked; X4's bytes go back at the stop. */

/* Entry points (callers in core/gate.c unless named; lua_* in lua/region_camera_kept_lua.h).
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

/* Parts, in include order (each needs only the ones above it), included through
 * determinism/attention/region_camera_parts.h with the modules the region camera includes between
 * them (a part in Rust: its C off); determinism/attention/region_camera/types.h before them:
 *   (the parts header itself)                                 the stand-in blocks on the page per stand-in
 *   determinism/attention/region_camera/addresses.h           the fields work's 9.00 addresses
 *   determinism/attention/field_scan.h                        own module
 *   determinism/attention/region_camera/sites.h               the patch sites: loads, calls, jumps; the pins
 *   (the parts header itself)                                 the state every part shares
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

#include "determinism/attention/region_camera/types.h"
#else
#include "determinism/attention/region_camera/rust.h"
#endif
#include "determinism/attention/region_camera_parts.h"
#ifndef X4MP_RUST_REGION_CAMERA

#ifdef X4MP_RUST_SHELL_CHECK
#include "determinism/attention/region_camera/rust_check.h"
#endif
#endif
