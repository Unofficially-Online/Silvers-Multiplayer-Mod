//! Travel determinism: the pathing pass's batch jobs run in batch order on the pathing thread, not on X4's job threads
//! at random. RunPass's two job queue calls come here (thunk slot 4048): each batch runs inline with a fixed job
//! context and key (or is only recorded for path_parallel), its members' saved IDs hashed in X4's visiting order.
//! Also the pathing join's timing (PATH_JOIN rows). Kept C: c_kept_pins.h (the four pins), c_kept.h (the two 8-byte
//! code-word swaps, arming, restore, ownership, the pins' unpatched view). History: docs/native/history/travel_determinism.md
mod batches_apply;
pub mod c_api;
mod lua_export;
mod orders_compute;
mod payloads_verify;
mod rows_write;
mod state;
mod timings_count;
mod types;

pub use state::STATE;
