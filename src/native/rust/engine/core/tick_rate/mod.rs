//! Tick rate: the dynamic step rate. The relay changes the step rate in play, on every client at the same step,
//! from the clients' load reports (NGLOAD); each change is an entry (epoch, first step, rate) carried by every
//! permit, applied at its step after the pace hold and before FrameTick. LOCKSTEP-CRITICAL: it sets each step's dt.
//! Turn on: native_gate_tick_dynamic = '20:60' (session default; relay --tick-dynamic).
//! Limits: Windows gate only; not with peer links or wire crypto; any entry error stops the session (232).
//! History: docs/native/history/tick_rate.md
mod c_api;
mod entries_apply;
mod entries_decode;
mod entries_verify;
mod loads_count;
mod lua_export;
mod rate_arm;
mod state;
mod status_write;
mod steps_count;
mod types;
