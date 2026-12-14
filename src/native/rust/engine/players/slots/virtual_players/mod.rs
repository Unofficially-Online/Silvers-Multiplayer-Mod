//! Virtual players: the state X4 keeps for its one player, by class (every byte of input, controller and player
//! state one player owns), gathered, swapped per slot and hashed; and 'observe', a measurement of which bytes change
//! (passes, guard pages, the InputMapping census). Kept C: the tables (X4's numbers the neighbours and tests read),
//! the pins and the 'construct' spike with X4's own player factory (vps_make).
//! Turn on: the live parts serve the pilot slots; native_gate_virtual_players = 'observe' | 'construct' measures.
//! History: docs/native/history/virtual_players.md
mod c_api;
mod census_read;
mod guard_count;
mod handler_find;
mod lua_export;
mod observation_count;
mod observe_arm;
mod player_read;
mod regions_read;
mod regions_write;
mod scope_set;
mod state;
mod status_write;
mod types;
