//! Cutscene ready: a cutscene's ready event comes on the game clock, at the same tick on every client. X4 posts it
//! when the shown object has streamed in, which differs per PC; here X4's own post never runs (one jump makes it
//! "already posted") and the gate posts X4's event 2.0 s of game time after a cutscene first shows.
//! Turn on: native_gate_cutscene_ready = true, with serial pathing (session default). Stop reason 178.
//! Limits: a talking head may show before its body has streamed in. History: docs/native/history/cutscene_ready.md
mod c_api;
mod cutscenes_apply;
mod lua_export;
mod module_arm;
mod patch_restore;
mod pins_verify;
mod rows_log;
mod site_read;
mod state;
mod status_write;
mod types;
