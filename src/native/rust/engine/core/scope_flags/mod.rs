//! Track camera events, cache builds and render passes on the UI thread to spare stack walks.
mod c_api;
mod copies_restore;
mod entries_apply;
mod hooks_install;
mod hooks_restore;
mod lua_export;
mod queries_resolve;
mod status_write;
mod thread_verify;
mod types;
mod x4_needs;
