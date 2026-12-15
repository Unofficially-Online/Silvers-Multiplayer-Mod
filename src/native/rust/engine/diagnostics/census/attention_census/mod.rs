//! Attention census: counts the live components at each attention level, by class and by sector.
//! It shows what each player's surroundings cost and what is held at high detail that no player sees.
//! Use it in a performance run; turn it on with native_gate_attention_census = N (a count every N ticks).
//! Limits: read only, a few tens of ms per count; full tables are counted, never fail the gate.
//! History: docs/native/history/attention_census.md
pub mod c_api;
mod components_count;
mod lua_export;
mod rows_write;
mod sectors_find;
mod state;
mod status_write;
mod x4_needs;
