//! Join passes: a joiner runs the session's synced passes of the join tick T before its first step. At its admission
//! the traffic and region passes are waited out and seeded with key(T-1), the view data latched, the travel snapshot
//! taken, and the passes kicked and joined as the session's were. A failed step refuses the admission.
//! Turn on: native_gate_join_passes_admit, a join default. History: docs/native/history/join_passes.md
mod admission_arm;
mod c_api;
mod kicks_apply;
mod lua_export;
mod passes_apply;
mod state;
mod status_write;
