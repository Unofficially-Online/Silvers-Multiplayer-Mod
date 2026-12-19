//! UI keys: the chat's keyboard, read here because X4's UI Lua cannot call Windows.
//! gate.ui_key(vk) gives a key's state while this X4's window is in front; gate.ui_key_map maps scan codes;
//! gate.ui_char_key names the key (and Shift / AltGr) that types a character on this layout.
//! gate.ui_foreground() says whether the window is in front, and when it comes back it runs X4's own
//! cursor-mode refresh, so the mouse steers again after Alt+Tab.
//! No switch of its own: always there for the chat. Never the simulation.
//! History: docs/native/history/ui_keys.md
mod c_api;
mod focus_latch;
mod keys_read;
mod lua_export;
mod state;

pub use state::STATE;
