//! Periodic stack samples of the simulation thread or one of its joined passes.
//! The worker caches unwind tables before sampling and resumes the target before counting a stack.
//! The UI reads the counters and drains long steps without blocking the worker.
mod c_api;
mod counts_record;
mod frames_walk;
mod lua_export;
mod modules_find;
mod sampler_run;
mod spikes_record;
mod state;
mod status_write;
mod threads_follow;
mod types;
mod x4_needs;
