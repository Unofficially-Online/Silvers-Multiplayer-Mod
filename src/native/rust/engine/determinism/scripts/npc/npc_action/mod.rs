//! NPC action: names each script action's MD cue and writes rows of the NPC use-case lifecycle. Every action from
//! the nested action hook passes here; when rows are wanted an action of the NPC use cases gets a row with its
//! static cue's path, and the speech action marks the row that owns its speech request. Also the cue-name layout
//! pins the script RNG checks. Turn on rows: native_gate_npc_lifecycle or native_gate_npc_diag; none in play mode.
//! C: determinism/scripts/npc/npc_action.h; card RESHAPE/inventory/port/cards/determinism-scripts-npc-npc_action.md.
//! History: docs/native/history/npc_action.md
mod actions_observe;
mod c_api;
mod lua_export;
mod names_read;
mod state;
pub(super) mod types;
