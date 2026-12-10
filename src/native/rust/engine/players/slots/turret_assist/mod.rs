//! Turret assist: a player 2..N ship's turrets in "attack my current target" fire at that player's target. X4
//! answers mode 13 with its own player's soft target (slot 1's on every client); at that call the rule keeps X4's
//! answer for every other ship and, for a turret of the ship a slot 2..N player is seated in, answers that
//! player's soft target instead, the same on every client. Turn on: native_gate_turret_assist (stop 239).
//! History: docs/native/history/turret_assist.md
mod c_api;
mod lua_export;
mod site_install;
mod state;
mod status_write;
mod target_answer;
mod types;
