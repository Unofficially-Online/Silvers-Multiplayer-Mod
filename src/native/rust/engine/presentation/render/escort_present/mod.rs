//! Escort present: a ship that protects a player's own ship is drawn in that player's colour, as an ally.
//! X4 colours a ship green only when the player's faction owns it, so a story wingman showed as a stranger. On this
//! client only, X4's two UI tests of "the player's own" say yes for this player's escorts: the target brackets, the
//! target monitor, the map and the HUD radar. Ownership in the simulation stays X4's.
//! Turn on: native_gate_escort_present (on in every session; display only). Limits: at most 16 escorts.
//! History: docs/native/history/escort_present.md
mod c_api;
mod escorts_find;
mod escorts_set;
mod hooks_install;
mod hooks_restore;
mod lua_export;
mod owners_resolve;
mod pins_verify;
mod state;
mod status_write;
mod types;
