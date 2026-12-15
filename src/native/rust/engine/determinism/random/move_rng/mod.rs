//! Move RNG: station people, signal leaks and players draw on their own keyed word, and their animations end by
//! the simulation's time. Their Moves run on a word keyed by tick, portable ID and class (two swapped vtable
//! entries plus players/player_timer.h); the body clock answers X4's three animation questions (three swapped
//! entries of the character class) from the simulation's time for the body whose Move runs.
//! C: determinism/random/move_rng.h; card: RESHAPE/inventory/port/cards/determinism-random-move_rng.md.
// C's `!(x > 0.0)` tests stay as written: they pass NaN through as the C does.
#![allow(clippy::neg_cmp_op_on_partial_ord)]
mod answers_filter;
pub mod c_api;
mod characters_get;
mod characters_set;
mod clock_compute;
mod entries_restore;
mod load_clock;
mod lua_export;
mod notes_find;
mod observations_set;
mod pins_verify;
mod plays_set;
mod rows_log;
mod scope_set;
mod session_arm;
mod sites;
mod state;
mod status_write;
mod types;
