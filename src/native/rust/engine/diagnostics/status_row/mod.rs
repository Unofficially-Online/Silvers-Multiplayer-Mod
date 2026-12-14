//! Status row cut: a row too long for its buffer is cut, marked " ...CUT" and counted, never nil (the probe
//! stops the session on a nil row). Every Lua status method ends with srow_done. Always on: no switch.
//! History: docs/native/history/status_row.md
mod c_api;
mod cuts_count;
mod lua_export;
mod rows_cut;
mod state;
mod status_write;
mod types;
