//! UI build: building, crew, ship and mod menus send a player's calls as batches, run everywhere at one tick. A
//! claimed call goes into this client's open batch and the menu gets a predicted answer; every client runs the
//! batch record by record in the probe's frame; the receipt UIBUILD_1 folds every batch and answer. PART 1 of a
//! part-wise port: the state, the refusals, the batches out, the reassembly, the rows, the arming and the Lua
//! surface are Rust; the record codec, the capture and the apply stay C (ui_build/c_kept_*.h) and reach the state
//! under its C names. Turn on: the build and assets families of native_gate_ui_replay. Limits: in factions mode
//! players 2+ use only the claims that run in their faction scope. History: docs/native/history/ui_build.md
mod batch_flush;
pub mod c_api;
mod claims_arm;
mod lua_export;
mod parts_join;
mod refusal_note;
mod rows_write;
mod state;
mod types;
