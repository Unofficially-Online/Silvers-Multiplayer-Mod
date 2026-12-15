//! HUD boxes: the HUD's boxes and icons around ships move in every drawn frame, not once a step. X4's target system
//! places them in a script that runs once a step; in every drawn frame a small Lua chunk in the target system's
//! state moves them to the frame's projection and X4's scene update runs once more. Display only. Turn on:
//! native_gate_hud_boxes (on in every session; needs native_gate_player_colours). Limits: a failed chunk or call
//! turns it off for the session; a closed Lua state is never called. History: docs/native/history/hud_boxes.md
mod boxes_arm;
mod boxes_inject;
pub(crate) mod c_api;
mod frame_apply;
pub(crate) use frame_apply::frame;
mod lua_export;
mod scene_find;
mod sentinel_keep;
mod state;
mod status_write;
pub(crate) mod types;
