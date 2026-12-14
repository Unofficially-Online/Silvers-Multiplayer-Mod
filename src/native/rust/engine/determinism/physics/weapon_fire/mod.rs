//! Weapon fire: every weapon shot draws from its own keyed word, so a shot's time, spread and effects match. X4's
//! per-shot function (slot 998 of Weapon and Turret) draws them from the thread's random word; both slot-998
//! entries lead to our hook, which in an admitted frame runs the shot on a word seeded from (tick, the weapon's
//! portable key, shot index, call ordinal) and puts the caller's word back. A joiner's guns make no shot until its
//! admission. On in every session: native_gate_weapon_fire_rng. Stop 132. History: docs/native/history/weapon_fire.md
mod c_api;
mod entries_install;
mod entries_restore;
mod lua_export;
mod module_verify;
mod ordinals_count;
mod pins_verify;
mod shot_apply;
mod state;
mod status_write;
mod types;
