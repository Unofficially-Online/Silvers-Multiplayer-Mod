//! Timer resolution and full speed: wall-clock settings of this X4 process while the gate runs. Full speed
//! opts out of Windows power throttling, so a covered or minimized host keeps its clocks. Turn on:
//! native_gate_full_speed (session default on); native_gate_timer_resolution (1..15 ms) is off (an
//! experiment). Limits: process-local and wall-clock only; no simulated value depends on either. History:
//! docs/native/history/timer_resolution.md
mod c_api;
mod lua_export;
mod period_arm;
mod period_restore;
mod state;
mod status_write;
mod throttling_arm;
mod types;
