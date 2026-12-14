//! Foot transport: players 2..N on foot travel by X4's transporter as player 1 does. X4's carry searches the
//! container's tree for who stands on the transporter; a walking slot's player is not in that tree, so the carry
//! of a slot's own travel moves that slot's player: the same transforms X4 takes, then the upward pointer to the
//! target's room and X4's own room handler. Simulation state, the same on every PC. Part of
//! native_gate_pilot_foot_bodies; a slot's "Travel to" is captured through native_gate_ui_compslot.
//! History: docs/native/history/pilot_foot_transport.md
mod c_api;
mod event_dispatch;
mod lua_export;
mod place_compute;
mod room_find;
mod slot_carry;
mod state;
mod transport_install;
mod travel_note;
mod types;
