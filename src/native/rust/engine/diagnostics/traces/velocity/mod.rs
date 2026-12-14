//! The fixture ships' SetVelocity calls and controller state, reported by gate.velocity.
//! History in docs/native/history/velocity.md.
mod c_api;
mod calls_record;
mod entry_install;
mod lua_export;
mod state;
pub(super) mod trace;
mod x4_needs;
