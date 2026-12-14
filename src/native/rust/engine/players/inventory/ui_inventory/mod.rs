//! UI inventory family, native part: what the Lua family cannot capture of a player's inventory clicks. A Drop
//! click becomes an event of the clicking player's slot, run on every PC in that slot's scope; the calls the
//! family's buttons make (money, blueprints, research, a trade deal) are recorded as rows of the click, not run.
//! Turn on: the 'inventory' family of native_gate_ui_replay (on by default; needs native_gate_ui_guard).
//! Limits: players 2..N need native_gate_missions_per_player; another player's inventory is refused.
//! History: docs/native/history/ui_inventory.md
mod c_api;
mod claims_resolve;
mod digits_write;
mod drops_encode;
mod entries_find;
mod inventory_arm;
mod lua_export;
mod records_write;
mod scopes_set;
mod state;
mod status_write;
mod types;
