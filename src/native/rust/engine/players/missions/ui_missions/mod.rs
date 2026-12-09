//! UI missions: a player's mission and conversation clicks run on every PC, in order, as UI replay events. X4's
//! mission buttons and dialog choices reach MD at once, so a click would change only one PC's world: the UI
//! guard's hook captures the call on the clicking PC (op 0x48 missions, 0x49 conversation); every PC makes the
//! same call later, a cue travelling as its ID and a check of its script module's name.
//! Turn on: native_gate_ui_replay families 'missions' and 'conversation' with native_gate_ui_guard (on).
//! History: docs/native/history/ui_missions.md
mod c_api;
mod calls_encode;
mod checks_compute;
mod cues_find;
mod events_verify;
mod kinds_find;
mod lua_export;
mod managers_read;
mod missions_apply;
mod missions_arm;
mod pins_verify;
mod references_encode;
mod references_resolve;
mod rows_write;
mod state;
mod status_write;
mod types;
