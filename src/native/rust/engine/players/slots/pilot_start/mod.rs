//! Pilot start: a continued session puts players 2..N back where they were saved, in their suit or on foot.
//! Suit: the slot's hull is the saved suit, so it is marked out in its suit, with the ship it left as home.
//! Foot: two ticks into the window the slot stands up and is put into the saved room at the saved place, as the
//! board does; at a saved post aboard another ship of its faction it sits there in the same step.
//! Turn on: always, from the save (gate.pilot_slot_start_foot / _suit before the first seat).
//! History: docs/native/history/pilot_start.md
mod c_api;
mod lua_export;
mod posrot_compute;
mod starts_resolve;
mod state;
mod types;
