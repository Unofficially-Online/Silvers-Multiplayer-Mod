//! NPC provenance: what started each named MD execution: its cue's event, links, ancestors and native owner
//! (diagnostic). The interpreter entry keeps a frame per ExecState run on this thread and compares it with
//! X4's current-ExecState global, so the owner of a cue execution (an AI script or another cue) is named when
//! it ran under our bracket. Event values are decoded only for known event and value types; others stay
//! opaque. On with native_gate_npc_diag; rows with native_gate_npc_provenance (both diagnostic). Pinned to
//! this X4 build; tokens and names are observations only. C: determinism/scripts/npc/npc_provenance.h; card
//! RESHAPE/inventory/port/cards/determinism-scripts-npc-npc_provenance.md. History:
//! docs/native/history/npc_provenance.md
mod c_api;
mod cues_read;
mod frames_scope;
mod guards_read;
mod lua_export;
mod owners_read;
mod pins_verify;
mod samples_capture;
mod state;
mod types;
