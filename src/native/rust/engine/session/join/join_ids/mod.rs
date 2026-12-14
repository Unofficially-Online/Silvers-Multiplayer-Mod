//! Join IDs: a joiner's saved objects and MD cues keep the runtime IDs they have on the session. During the joiner's
//! load a saved object takes its saved slot and anything else a private load list; at the admission the shared
//! list's head jumps over what the load left to the session's next slot, so every later allocation matches.
//! In Rust: the stage and the counters, the head's skip at the admission, the status field and the replay's set-up
//! and end. Kept C: the hooks' per-thread state, placing, the load list, the replay's allocations and its list,
//! the cues, routing, the three hooks, arm and restore (join_ids/c_shared.h, c_kept_place.h, c_kept_arm.h).
//! History: docs/native/history/join_ids.md
mod c_api;
mod head_move;
mod replay_set;
mod state;
mod status_write;

pub use head_move::skip_to;
pub use replay_set::{replay_end, replay_start};
pub use state::STATE;
pub use status_write::write_status;
