//! Sample the twelve fixed ships twice at the joined frame boundary. The canonical bytes can
//! be released only while the two samples agree and the local clocks and bank selectors hold.
//! History in docs/native/history/portable_windows.md.
mod actor_read;
pub mod c_api;
mod config_apply;
mod frame_read;
mod hold_read;
mod identity_set;
mod lua_export;
mod status_write;
mod types;
mod x4_needs;
