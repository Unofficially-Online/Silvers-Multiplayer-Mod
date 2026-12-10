//! Pilot bomb: the suit's bomb launcher works for every player, from the replayed records. A launcher's Move
//! (U::BombLauncher slot 674) runs X4's Move in its slot's scope with the slot's triggers of the tick and its
//! recorded camera pick in place, then puts them back; the capturing client records its pick with the trigger.
//! The pins, the vtable swap, arming, the check and the restore stay a kept C part.
//! Turn on: native_gate_pilot_bomb = true (session default; needs pilot_fire); stop reason 258.
//! History: docs/native/history/pilot_bomb.md
mod c_api;
mod launcher_find;
mod lua_export;
mod move_apply;
mod pick_read;
mod state;
mod status_write;
mod types;
