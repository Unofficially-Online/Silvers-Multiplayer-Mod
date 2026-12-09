//! AI wait RNG: every saved AI Wait restored at a load draws its duration from a key, the same on every PC.
//! X4 re-evaluates a saved Wait's random duration while it loads, from the loading thread's own RNG word; around
//! each Reattach the word is set to lockstep_seed(DOMAIN, tick, owner's saved ID, script stream, ordinal, start)
//! and put back afterwards. Entry: world wait's hook (determinism/scripts/world_wait.h); the entry patch is a
//! kept C part (c_kept.h). C: determinism/scripts/ai_wait_rng.h; card
//! RESHAPE/inventory/port/cards/determinism-scripts-ai_wait_rng.md.
mod c_api;
mod gaps_count;
mod lua_export;
mod names_find;
mod names_set;
mod ordinals_count;
mod records_write;
mod session_arm;
mod state;
mod status_write;
mod streams_compute;
mod types;
mod waits_apply;
