//! Pilot collect: a slot 2..N ship picks up its own deployables and ware containers, as X4's player does. X4's
//! touch handlers give them back only to its own player's ship; their vtable entries run X4's handler in slot k's
//! scope when the toucher is slot k's ship, and the collect sound plays on that client only. The pins, the page
//! of the sound calls' jumps and the code and vtable writes stay a kept C part (c_kept.h).
//! Turn on: installed with pilot_death's notices (native_gate_pilot_death, default); the sound rule needs
//! native_gate_local_audio.
//! History: docs/native/history/pilot_collect.md
mod c_api;
mod sound_play;
mod state;
mod status_write;
mod take_check;
mod touch_apply;
mod toucher_find;
mod types;
