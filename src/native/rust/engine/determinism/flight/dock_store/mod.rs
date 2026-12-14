//! Dock store: a docked ship with any player aboard stays on its pad, as X4 keeps player 1's. X4 clears a pad by
//! moving the docked ship into the station's storage, but first asks a rule that knows only its one player. Nine
//! calls of that rule go through ours: X4's answer, then "no" for a ship with any player aboard, for the pad a
//! player on foot stands on, and in the pad search for a ship a player flew last. Stop 233. On in every session:
//! native_gate_dock_store. Kept C: the call table and the pins (rvas and code bytes), the tests' hooks.
//! C twin: determinism/flight/dock_store.h.

pub mod c_api;

mod call_bytes;
mod calls_install;
mod keeper_find;
mod lua_export;
mod page_write;
mod rule_answer;
mod state;
mod status_write;
mod store_arm;
mod types;
