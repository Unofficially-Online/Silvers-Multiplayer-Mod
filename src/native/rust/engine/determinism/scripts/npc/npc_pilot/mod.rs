//! NPC pilot: every AI script run, event and execution of one saved pilot of the census fixture save, with
//! its parent owner (diagnostic). It only reads: no Value decoding, no RNG scope, no engine call. On with
//! native_gate_npc_pilot = the saved ID (diagnostic, off); needs native_gate_npc_diag and the interrupt
//! hooks. UI thread only; LIMIT rows, DEPTH levels; context tokens are local only. C:
//! determinism/scripts/npc/npc_pilot.h; card
//! RESHAPE/inventory/port/cards/determinism-scripts-npc-npc_pilot.md. History:
//! docs/native/history/npc_pilot.md
mod c_api;
mod lua_export;
mod parents_read;
mod runs_observe;
mod state;
mod tokens_assign;
mod types;
mod watch_arm;
