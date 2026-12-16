//! UI compslot: what a player clicks on foot (seats, airlocks, transporters, panels, bombs, people) works for every
//! player. A click's action class is peeked without running it, checked per slot, and replayed on every client at
//! one tick as that player's; some only open a menu, which stays local.
//! Turn on: native_gate_ui_compslot (on in every session; part of native_gate_ui_replay).
//! Limits: classes without a verdict row stay refused; a joiner forgets which panels a player hacked.
//! History: docs/native/history/ui_compslot.md
mod c_api;
mod chair_check;
mod chair_pick;
mod classes_read;
mod clicks_encode;
mod clicks_resolve;
mod compslot_arm;
mod crate_open;
mod events_apply;
mod groups_settle;
mod lift_decide;
mod parts_apply;
mod performs_filter;
mod seats_resolve;
mod state;
mod status_write;
mod types;
mod x4_needs;
