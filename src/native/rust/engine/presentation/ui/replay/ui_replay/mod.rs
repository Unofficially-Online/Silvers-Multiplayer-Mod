//! UI replay: a player's world-changing UI actions become events of that player's slot, run on every client at the
//! same tick in that player's scope, through X4's own function. In Rust: the capture (the local phase, the refusal
//! rows, this client's event queue, the references), the section (its rules, take, stage) and the status row; the
//! hooks, sites, travel, soft target, calls, apply, queue editor, frame and install stay C
//! (presentation/ui/replay/ui_replay/*.h through ui_replay_parts.h).
//! Turn on: native_gate_ui_replay = every family (on in every session; needs the stock slots). Stop 164.
//! History: docs/native/history/ui_replay.md
pub mod c_api;
mod events_push;
mod refs_encode;
mod refusals_note;
mod sections_stage;
mod sections_take;
mod sections_verify;
mod state;
mod status_write;
mod types;

pub use state::STATE;
