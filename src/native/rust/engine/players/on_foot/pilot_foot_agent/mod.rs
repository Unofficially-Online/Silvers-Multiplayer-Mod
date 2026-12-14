//! Foot agent: a walking player 2..N keeps its own crowd agent when the gate moves it between rooms. X4 moves a
//! player's crowd agent only in ConnectTo; before each Move of a slot's player a stale agent is released as
//! ConnectTo would, and X4 asks for a new one where the player stands. Part of native_gate_pilot_foot_bodies.
//! History: docs/native/history/pilot_foot_agent.md
mod agents_apply;
mod agents_install;
mod c_api;
mod helpers_find;
mod state;
mod types;
