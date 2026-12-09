//! Order canon: generated loadouts and script tables follow macro and ware IDs, not heap addresses. The 14 candidate
//! picks of GenerateLoadout sort their candidates by macro ID first ('canonical', the default); the script table
//! comparator orders wares and macros by ID. 'observe' only counts. A failure stops the session (stop 173). The
//! second half is a read-only census of the macro and ware databases in address order (native_gate_address_order).
//! Kept C: c_kept.h + c_kept_arm.h (the pick entry, both stubs as machine code on a near page, pins, swaps, unwind
//! entry, arming, ownership, check, restore), c_shared.h (oc_page). History: docs/native/history/order_canon.md
pub mod c_api;
mod census_arm;
mod census_write;
mod ids_read;
mod lua_export;
mod maps_read;
mod order_resolve;
mod picks_apply;
mod rows_write;
mod state;
mod types;
mod window_set;

pub use state::STATE;
