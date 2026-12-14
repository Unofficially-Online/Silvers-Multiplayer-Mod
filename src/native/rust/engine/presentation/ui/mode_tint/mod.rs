//! Mode tint: the cockpit tint of a player 2..N's own travel drive, long-range scan or scan mode.
//! X4 tints the cockpit from mode scripts that hear player 1 only; gate.mode_tint(activity) sets X4's tint globals as
//! X4's own SetCockpitTintAction does, on this client's screen only (display only: nothing reaches the simulation).
//! Turn on: no own switch; the UI replay calls it when this client's mode changes (native_gate_ui_replay).
//! Limits: a steady colour, without X4's pulse while the travel drive charges.
//! History: docs/native/history/mode_tint.md
mod c_api;
mod lua_export;
mod pins_verify;
mod state;
mod status_write;
mod tint_apply;
mod types;
