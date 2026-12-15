//! Read X4's render counters on the UI thread after checking the three sites that identify the block.
//! The diagnostic does not install a hook or modify the counters.
pub mod c_api;
mod lua_export;
mod pins_check;
mod words_write;
