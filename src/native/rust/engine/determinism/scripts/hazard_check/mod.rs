//! Hazard check: every player's hazardous-region check and its warning click run on the tick grid.
//! X4 checks once a real second at a phase each PC sets at load; a check posts Betty's warning signal and the click
//! draws from the player's RNG, so clients parted near a hazard. Around each Move of a player object the check's
//! and the click's deadlines become X4's "check now" on a tick where tick % tick_hz == 0, else real time + 1.0.
//! On in every session: native_gate_hazard_check (needs native_gate_player_timer). Stop reason 253.
//! History: docs/native/history/hazard_check.md
mod c_api;
mod deadlines_set;
mod hooks_arm;
mod hooks_restore;
mod hooks_verify;
mod lua_export;
mod outcomes_count;
mod pins_verify;
mod state;
mod status_write;
mod types;
