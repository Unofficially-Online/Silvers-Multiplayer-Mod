//! View cameras: the cameras of the simulation's own cutscenes count as viewers on every client.
//! Without it a comm call filmed a bare hull: view points have no camera, so nothing raised the ship.
//! A shot noted at its attention call becomes a stand-in camera at the next latch, anchored where X4's is.
//! Turn on: native_gate_view_cameras and native_gate_view_cameras_animated = true; on in every session.
//! Limits: a player who joins during a call has none of its cameras until the call ends.
//! A part of view points (under view_lock); the frame-register walk that finds a shot stays C (c_kept.h).
//! History: docs/native/history/view_cameras.md
mod c_api;
mod cameras_latch;
mod lua_export;
mod module_arm;
mod pins_check;
mod shots_note;
mod state;
mod status_write;
mod types;
