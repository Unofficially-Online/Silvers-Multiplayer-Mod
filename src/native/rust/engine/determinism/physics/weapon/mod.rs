//! Deterministic Move calls for registered fixture guns. A shot inherits the current gun's actor and slot.
//! Unregistered weapons still pass through actor_all when enabled. See docs/native/history/weapon.md.
mod c_api;
pub(super) mod entries_install;
mod lua_export;
mod move_apply;
mod move_index;
mod samples_find;
pub(super) mod types;
