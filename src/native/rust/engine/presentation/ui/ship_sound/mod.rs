//! Ship sound RNG: a ship's sound start draws its random numbers from a private word, not the simulation's. X4's
//! start of a ship's sounds draws from the thread's word, and two of its callers decide per client (the cockpit's
//! local input and the camera entering a ship), so the extra draws moved the simulation's numbers. The seven ship
//! classes' vtable slot points at a wrapper that runs X4's start on a private word.
//! History: docs/native/history/ship_sound.md.
mod c_api;
mod hook_arm;
mod hook_verify;
mod lua_export;
mod pins_verify;
mod slots_restore;
mod sound_apply;
mod state;
mod status_write;
mod types;
