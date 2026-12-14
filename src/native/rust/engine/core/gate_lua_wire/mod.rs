//! The wire methods on the UI thread. Configuration precedes start, then each report seals one input.
pub mod c_api;
mod inputs_apply;
mod lua_export;
mod status_export;
