//! Player gone: no flush of a player's objects into X4's player after X4 released it at the world's teardown.
//! Players 2..N are U::Player objects too and outlive X4's singleton; one whose maps still held objects at
//! the teardown made X4 read the gone player and crash. Four calls in U::Player's flushes go through stubs
//! that hand nothing while the singleton is gone, and call X4 unchanged otherwise. Turn on: with
//! native_gate_crash_note = true (session default), at the gate's start, for X4's whole life. Limits: never
//! taken back (the players outlive a gate stop). History: docs/native/history/player_gone.md
mod c_api;
mod guard_call;
mod guard_install;
mod site_read;
mod site_swap;
mod state;
mod types;
