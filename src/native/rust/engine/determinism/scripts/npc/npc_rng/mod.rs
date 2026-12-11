//! NPC RNG: the hook on X4's script interpreter entry, plus an excluded experiment that keyed MD draws.
//! ExecState_Run's entry jumps here: the keyed script RNG opens its scope, the NPC trigger, pilot and provenance
//! observers run when asked, then X4's interpreter runs. Installed by the script RNG ('key' in every session) or
//! the NPC options. Limits: the experiment's key is no identity for duplicate cue instances.
//! C: determinism/scripts/npc/npc_rng.h; card RESHAPE/inventory/port/cards/determinism-scripts-npc-npc_rng.md.
//! History: docs/native/history/npc_rng.md
mod c_api;
mod entry_observe;
mod keys_find;
mod lua_export;
mod patches_install;
mod runs_observe;
mod state;
mod types;
