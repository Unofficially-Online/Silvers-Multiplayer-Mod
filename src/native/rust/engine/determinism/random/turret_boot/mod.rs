//! Turret boot: no turret weapon-mode update before the first admitted step. X4's update sets a turret's next update
//! time with a draw from the thread's own RNG word, and seven ship moves run before the first step outside any keyed
//! scope; until the first step the update is skipped, so a turret keeps the time it was built with. On in every
//! session (Windows gate): native_gate_turret_boot = true. The near page, its trampoline, the pins and the call-site
//! swap stay C (c_kept.h). C: determinism/random/turret_boot.h; card:
//! RESHAPE/inventory/port/cards/determinism-random-turret_boot.md.
pub mod c_api;
mod lua_export;
mod session_arm;
mod state;
mod status_write;
mod types;
mod updates_filter;
