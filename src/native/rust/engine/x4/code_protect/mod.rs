//! The gate's policy for concurrent writers, sharing its lock and tracked pages with the C freezer.
mod access_check;
mod c_api;
mod lua_export;
mod pages_track;
mod request_apply;
mod status_write;
