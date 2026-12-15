//! A local menu or dialog key can only end its owner's conversation, at replay on every client.
//! Outside input capture, X4's own cancels run through the trampoline. Armed with conversation_owner.
//! History: docs/native/history/conversation_cancel.md
mod c_api;
mod cancels_resolve;
mod dialog_apply;
mod entry_install;
mod entry_restore;
mod entry_verify;
mod pins_verify;
mod state;
mod stubs_encode;
mod types;
mod x4_needs;
