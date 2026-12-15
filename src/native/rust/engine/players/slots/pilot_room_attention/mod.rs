//! Pilot room attention: the room a player 2..N sits or walks in gets the attention X4 gives its own player's
//! (inroom), so the player and its ship computer keep their attention through zone changes. Slot 703 of the room
//! classes answers inroom for a room a seated slot's player is in, and the slots' pass has X4 recompute such a
//! room once. The pins, the vtable entry swaps, the arming check and the tick check stay a kept C part.
//! Turn on: native_gate_pilot_slots_room_attention (on in every session); installed with the slots' hooks.
//! History: docs/native/history/pilot_room_attention.md
mod c_api;
mod holder_find;
mod lua_export;
mod player_raise;
mod room_raise;
mod state;
mod status_write;
mod x4_needs;
