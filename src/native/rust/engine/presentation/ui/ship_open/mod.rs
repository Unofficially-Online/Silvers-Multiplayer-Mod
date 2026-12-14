//! Ship open: the ship a player 2..N sits in is open to that player, so sounds outside it are not muffled. X4
//! counts a ship as open only when its pilot post holds its controller; players 2..N are no child of their ship.
//! Here the ship's "is open" answer (vtable slot 1147 of six ship classes) says yes for a seated player's ship,
//! the same on every client. Presentation only: the answer reaches the sound's occlusion and nothing else.
//! Turn on: native_gate_ship_sound_open (on in every session; needs native_gate_pilot_present).
//! History: docs/native/history/ship_open.md
mod c_api;
mod entries_install;
mod lua_export;
mod opens_filter;
mod state;
mod status_write;
