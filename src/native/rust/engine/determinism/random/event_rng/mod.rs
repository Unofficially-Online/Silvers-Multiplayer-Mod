//! Event RNG: every due event X4 delivers runs inside its own keyed scope of the thread's random word.
//! A handler draws from the delivering thread's word, which agrees between clients only while every earlier draw
//! of the frame did; the word is set from (tick, source key, event type, due time) and put back after, also when
//! X4 throws. Boot and loading deliveries are keyed at tick 0. On in every session: native_gate_event_rng = 'key'.
//! Limits: rides event_order's delivery; needs the world identities. Stop 151.
//! History: docs/native/history/event_rng.md
pub mod c_api;
mod identity_find;
mod lua_export;
mod rows_log;
mod scope_set;
mod session_arm;
mod state;
mod status_write;
mod steps_count;
mod types;

pub use scope_set::deliver;
pub use state::STATE;
