//! Boot hold: X4's first AI update after the load runs in the first gated step, not during the boot. That update
//! runs while X4's radar and pathing threads still work ungated, so its order differed per PC. The hold skips
//! that one call during the boot; the first gated step's update then runs everything it held.
//! Turn on: native_gate_boot_hold = true, on in every session.
//! The Windows patch of X4's call (pins, the word's swap, arm, check, restore) stays C (boot_hold/c_kept.h).
//! History: docs/native/history/boot_hold.md
mod boot_admit;
mod c_api;
mod hold_apply;
mod lua_export;
mod state;
mod status_write;
mod types;
mod wakes_count;
