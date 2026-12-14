//! Macro arena: every macro of X4's database sits at an address set by its id's hash, so maps keyed by macro
//! pointer walk in the same order on every client. The database's macro allocation goes to a slot of a 2 TiB
//! reservation chosen by the id's hash; an audit every 600 ticks checks the database. The reservation and its
//! commits, the stubs, the call rewrites, the pins, the arming, the check and the restore are kept C
//! (c_kept*.h). C: determinism/creation/macro_arena.h; card
//! RESHAPE/inventory/port/cards/determinism-creation-macro_arena.md.
mod audits_compute;
pub mod c_api;
mod ids_compute;
mod lua_export;
mod routes_apply;
mod rows_log;
mod slots_find;
mod slots_place;
mod state;
mod status_write;
mod types;
