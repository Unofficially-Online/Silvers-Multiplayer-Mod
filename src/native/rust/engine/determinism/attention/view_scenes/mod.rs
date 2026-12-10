//! View scenes: a physics scene for every sector a player is in, the same on every client. X4 has A for its own
//! player's sector and B for its camera's; sectors take B, C, D.. in slot order, anchored at the first player's
//! zone, and Zone's and Highway's slot 943 answers from that table, then natively.
//! Turn on: native_gate_view_scenes = true (session default, with native_gate_physics_scenes); stop reason 165.
//! Limits: the extra scenes are never freed. History: docs/native/history/view_scenes.md
mod anchors_set;
mod asks_log;
mod c_api;
mod character_set;
mod lua_export;
mod scene_resolve;
mod scenes_arm;
mod slots_install;
mod state;
mod status_write;
mod steps_apply;
mod stub_write;
mod table_latch;
mod types;
