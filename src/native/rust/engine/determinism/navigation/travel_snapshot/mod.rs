//! Wingmen read a leader's travel flag from a copy made while pathing is idle. Batch job wrappers account
//! for the command splices still in flight at the serial join. Only the first completed pass moves the read.
//! Off by default and exclusive with travel determinism and parallel pathing.
//! History in docs/native/history/travel_snapshot.md.

mod agents_read;
pub mod c_api;
mod jobs_count;
mod lua_export;
mod pass_apply;
mod pins_verify;
mod sites_install;
mod state;
mod status_write;
mod types;
mod x4_needs;
