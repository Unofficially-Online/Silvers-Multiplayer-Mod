//! Pilot aim present: this client's own guns drawn at its latest aim, without the input delay.
//! While slot 10 draws, X4's joint values answer a solve that points each own gun at the newest aim, the HUD's
//! lock icon uses X4's lock rule on it, and the aim dots move onto the drawn gun. Presentation only.
//! Turn on: native_gate_pilot_aim_present = true (session default; needs native_gate_pilot_aim).
//! Kept in C (c_kept.h): the dot's call retarget through a stub on the slots' near page.
//! History: docs/native/history/pilot_aim_present.md
mod aim_resolve;
mod c_api;
mod dot_compute;
mod joints_compute;
mod joints_read;
mod lua_export;
mod module_arm;
mod pins_verify;
mod sample_compute;
mod sample_latch;
mod state;
mod status_write;
mod table_latch;
mod types;
