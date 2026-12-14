//! Gravidar posts (diagnostic, read only): a row for every radar contact change a unit posts.
//! A fight script wakes on event_gravidar_has_scanned, which once fired on one client only; after each keyed
//! unit apply that posted a change, one row names the added and removed contacts with their scan inputs.
//! Turn on: native_gate_gravidar_posts (needs gravidar_key_all); native_gate_gravidar_posts_probe follows a pair.
//! Limits: the Gravidar thread writes, the UI thread reads; rows past 2048 a tick are dropped.
//! History: docs/native/history/gravidar_posts.md
pub mod c_api;
mod entries_read;
mod keys_resolve;
mod lua_export;
mod posts_arm;
mod posts_log;
mod rows_write;
mod scanner_read;
mod sets_read;
mod state;
mod status_write;
