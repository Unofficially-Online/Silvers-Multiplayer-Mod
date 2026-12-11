//! Death: X4's ship kill listener runs on a keyed RNG word, so a wreck drifts the same on every client. The
//! listener in slot 8 of the small, medium, large and extra-large ship vtables runs X4's on the delivering
//! thread's word (its X4 TLS block +0x318) seeded from the tick, the ship's portable key and the kill reason
//! ('all'), or a fixture actor's on a seed of (tick, actor, call); the word is put back after, also when X4's
//! listener unwinds. Two diagnostic row rings: the keyed deaths and the wreck controller's pose reads. On in
//! every session: native_gate_death_rng = 'all'. The vtable entry's compare-and-swap stays C (c_kept.h). C:
//! determinism/random/death.h and death/death_all.h; card:
//! RESHAPE/inventory/port/cards/determinism-random-death_all.md.
pub mod c_api;
mod listener_run;
mod lua_export;
mod pose_record;
mod rows_note;
mod seed_mix;
mod slots_install;
mod state;
mod status_write;
mod types;
