//! NPC trigger: which fixture interrupt caused each named MD execution, as a candidate key (diagnostic). Each
//! interrupt of a fixture actor becomes a cause, keyed by tick, actor, script, position and range. Each named
//! execution under it gets a path key from its cause, parent, action and position. Repeated causes and ambient cues
//! stay unresolved. No RNG is written. On with native_gate_npc_diag; rows with native_gate_npc_trigger (both
//! diagnostic, off). Keys use image offsets of this X4 build: no identity across builds or platforms.
//! C: determinism/scripts/npc/npc_trigger.h; card RESHAPE/inventory/port/cards/determinism-scripts-npc-npc_trigger.md.
//! History: docs/native/history/npc_trigger.md
mod actions_scope;
mod c_api;
mod causes_begin;
mod keys_compute;
mod lua_export;
mod runs_observe;
mod state;
mod types;
