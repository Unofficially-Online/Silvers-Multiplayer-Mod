//! MD resume RNG: the cue delays X4 draws again while it loads a save come from keyed streams, the same on
//! every PC. Around Cue_ResumeAfterLoad's call of the delay evaluator the drawing thread's RNG word is set to
//! lockstep_seed(DOMAIN, tick, the cue path's hash, delay slot, ordinal, saved activation time) and put back
//! afterwards. The thunk entry and the Windows patch are a kept C part (c_kept.h). C:
//! determinism/scripts/md/md_resume_rng.h; card
//! RESHAPE/inventory/port/cards/determinism-scripts-md-md_resume_rng.md.
mod c_api;
mod delays_apply;
mod lua_export;
mod ordinals_count;
mod records_write;
mod state;
mod status_write;
mod types;
