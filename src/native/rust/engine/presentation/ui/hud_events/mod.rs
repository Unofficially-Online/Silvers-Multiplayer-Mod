//! HUD events: X4's HUD scripts set up again for a player 2..N on its own screen.
//! X4 tells its HUD about weapon group changes, teleports and the active mission for player 1 only; the gate
//! raises X4's own events in that client's presentation scope, so the scripts ask again for its ship. The mission
//! part posts X4 events on every client at one tick. Turn on: native_gate_hud_ship_refresh (weapons) and
//! native_gate_missions_per_player (mission); both on. History: docs/native/history/hud_events.md
mod c_api;
mod controller_find;
mod event_apply;
mod lua_export;
mod mission_apply;
mod pins_verify;
mod state;
mod status_write;
mod types;
