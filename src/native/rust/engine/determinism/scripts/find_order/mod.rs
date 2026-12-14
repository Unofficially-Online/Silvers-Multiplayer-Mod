//! Find order: the candidate lists of the find_* script actions in saved-ID order on every PC. X4 collects them
//! in container insertion order (find_ship, find_station ...) or in the address order of the spaces
//! (find_cluster_in_range, find_sector_in_range), so scripts that shuffle and take the first differed.
//! On in every session: native_gate_find_order = 'sort'; 'observe' measures without writing. Failures stop
//! (stop 92). Kept C: c_kept.h (the two thunk hooks), c_kept_swap.h (the rel32 swap).
//! History: docs/native/history/find_order.md
pub mod c_api;
mod calls_filter;
mod calls_log;
mod lua_export;
mod order_compute;
mod pins_verify;
mod rows_write;
mod sites_arm;
mod sites_restore;
mod state;
mod trees_apply;
mod types;
mod vectors_apply;

pub use state::STATE;
