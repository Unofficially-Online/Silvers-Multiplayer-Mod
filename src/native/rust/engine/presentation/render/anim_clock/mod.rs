//! Anim clock: animated parts (turrets, doors, fences) go on to their next stage at one time on every client. X4
//! moves a finished animation on when somebody first looks, so a client that drew a part moved it earlier; here a
//! sequence goes on at the time its stages ended, and a client's own drawing never moves on a part the simulation
//! hears. The rules, the state and the rows are Rust; the stubs' targets (the advance, the keyed picks), the
//! catch-up and the install stay C (c_kept_*.h). History: docs/native/history/anim_clock.md.
mod c_api;
mod context_find;
mod definition_keep;
mod hold_rules;
mod lua_export;
mod state;
mod status_write;
mod types;
