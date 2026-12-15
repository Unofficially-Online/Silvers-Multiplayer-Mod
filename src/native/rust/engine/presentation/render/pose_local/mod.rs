//! Pose local (performance, client-local, display only): X4's character pass 1 (XGfx::SActorCallback 0x129f680,
//! every actor instance once a step) does for a body this PC did NOT queue for drawing a motion update without
//! bones, a copy of its attachment transforms into the mesh data (SCharacterInstance +0x130, drawing only) and a
//! recompute of its bounds (0x1597c80, read by the culling). Bones of such a body do not move (pass 2 poses only
//! drawn bodies), so both are mostly repeated work. With this module a body not drawn here gets the copy and the
//! bounds once every K of its pass-1 visits (the motion update, clocks and flags stay X4's, every visit): a body
//! walking into view is culled on bounds at most K steps old. Nothing the simulation reads changes: X4 already
//! keys poses on this PC's camera (+0x2cf), so posed data differs between PCs in every in-sync session.
//! Modes: count (X4 decides, the visits that would be skipped are counted), on (skipped).
//! Turn on: native_gate_pose_local ('count' or 'on'; K 4). C: presentation/render/pose_local.h (empty entries).
//! Owner: perf-scene-2 (HOT SCENES lane).
mod body_decide;
mod c_api;
mod lua_export;
mod site_switch;
mod state;
mod status_write;
mod x4_needs;
