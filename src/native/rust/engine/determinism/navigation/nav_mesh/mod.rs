//! Control the navigation mesh worker at a join and publish its finished tiles on the agreed tick.
//! The gate, the worker and the tests share C state and callback slots.
//! History in docs/native/history/nav_mesh.md.

pub mod c_api;

mod agreement;
mod boxes_merge;
mod build_run;
mod cache_read;
mod children_count;
mod cost_estimate;
mod gather_pass;
mod geometry_note;
mod join_wait;
mod lua_export;
mod mesh_arm;
mod model_read;
mod poses_resolve;
mod publication_wait;
mod receipt_update;
mod release_wait;
mod rows_write;
mod session_reset;
mod sites_install;
mod sites_verify;
mod snapshot_hash;
mod state;
mod status_write;
mod tiles_apply;
mod timing;
mod types;
mod watch_install;
mod watch_rows;
mod worker_gate;
mod x4_needs;
