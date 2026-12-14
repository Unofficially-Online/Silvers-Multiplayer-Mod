//! Conversation cancel: a menu one player opens never ends another player's conversation. X4 cancels the
//! world's one conversation whenever its UI opens a menu; at the five menu-open call sites the cancel answers from
//! the conversation's owner (another player's goes on and the menu opens; the own one is kept and the menu not
//! opened); every other caller runs X4's cancel through the trampoline. Armed with conversation_owner.
//! History: docs/native/history/conversation_cancel.md
mod c_api;
mod cancels_resolve;
mod entry_install;
mod entry_restore;
mod entry_verify;
mod pins_verify;
mod state;
mod stubs_encode;
mod types;
