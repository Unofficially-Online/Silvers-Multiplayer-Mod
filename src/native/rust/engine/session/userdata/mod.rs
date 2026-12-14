//! Userdata view: X4's profile userdata is one table of the session; a menu's own writes stay local. At the
//! arming every key moves out of X4's two documents into the UI's shadow; then only the session's MD writes the
//! documents, the same on every client, and a joiner takes the saver's documents. The UI exports are redirected
//! through jumps on our page (kept C: the export table, the page, the shadow's C-heap strings, the move).
//! Turn on: native_gate_userdata_view, on in every session; stop 147 if an entry changes.
//! History: docs/native/history/userdata.md
mod c_api;
mod documents_apply;
mod documents_read;
mod exports_filter;
mod lua_export;
mod pins_verify;
mod state;
mod state_encode;
mod status_write;
mod text_decode;
mod types;
mod view_restore;
