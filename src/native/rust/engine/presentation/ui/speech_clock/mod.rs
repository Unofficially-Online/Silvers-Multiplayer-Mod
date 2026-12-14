//! Speech clock: the clock that times NPC speech lines starts the session at one value on every client.
//! Each client's boot adds a different time to X4's unpaused clock, and a line's end compared at another magnitude
//! can round to another frame; so right before tick 1's frame the clock is set to one value (it reaches the
//! simulation). Turn on: native_gate_speech_clock (on in every session); stop reason 196 when X4's code changed.
//! Limits: forward only; a clock already past the value refuses; a joiner takes the saver's clock instead.
//! History: docs/native/history/speech_clock.md
mod c_api;
mod clock_arm;
mod clock_read;
mod clock_set;
mod clock_verify;
mod lua_export;
mod pins_verify;
mod state;
mod status_write;
mod types;
