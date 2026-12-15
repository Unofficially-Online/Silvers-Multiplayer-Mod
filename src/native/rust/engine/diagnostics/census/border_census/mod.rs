//! Border census: counts which scripts start or interrupt each other across a sector border.
//! It asks whether X4's sectors could run apart and talk by messages alone.
//! Use it in a long run of a busy save; the probe arms it at tick 300 and logs counts and the busiest pairs.
//! Turn on: native_gate_border_census = true (excluded diagnostic, off by default).
//! Limits: read only; simulation thread only; at most 8192 distinct pairs, more only raise `full`.
//! History: docs/native/history/border_census.md
mod border_arm;
pub mod c_api;
mod lua_export;
mod rows_write;
mod scopes_count;
mod sectors_find;
mod state;
mod status_write;
