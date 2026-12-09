//! UI exports: the generic UI write guard, counting, refusing or relaying X4's FFI exports the UI calls. Every
//! named export that is not a query is redirected to a stub on our page (kept C code) whose common handler asks
//! the decision here: count, refuse ('block'), or capture the arguments so the input relay calls it on every
//! client at one tick. Turn on: native_gate_ui_exports = 'observe' | 'block' (off in sessions; soak overlays).
//! Stop 195: a redirected entry no longer holds our stub. History: docs/native/history/ui_exports.md
mod c_api;
mod calls_resolve;
mod captures_encode;
mod captures_read;
mod captures_write;
mod entries_restore;
mod entries_verify;
mod exports_arm;
mod lua_export;
mod marks_set;
mod names_filter;
mod names_find;
mod state;
mod status_write;
mod types;
