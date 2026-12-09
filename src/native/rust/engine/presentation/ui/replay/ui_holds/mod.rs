//! UI holds: what one client's UI shows never keeps a temporary ship alive in the simulation. X4 lets a
//! component its UI refers to (a HUD target, a menu) hold mass traffic ships and their sources; here the UI's two
//! hold calls (two re-pointed call sites) reach nothing of the simulation, and holds X4 took before the arming
//! are given back as X4 took them. Turn on: native_gate_ui_holds (on in every session).
//! History: docs/native/history/ui_holds.md
mod c_api;
mod holds_arm;
mod holds_count;
mod holds_filter;
mod lua_export;
mod maps_read;
mod sites_restore;
mod state;
mod status_write;
mod types;
