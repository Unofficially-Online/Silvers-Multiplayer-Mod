//! Radar events: X4's "radar has scanned" event for AI scripts (AIScriptContext's OnGravidarHasScanned vtable
//! entry names our hook), run in the radar's creation origin scope on a checked thread, a row per fixture
//! actor. Objects a script makes while it handles the event get the radar's origin: their keys match.
//! Turn on: native_gate_radar_diag (boot option bit 36), on in every session. Limits: RADAR_EVENT_LIMIT rows
//! until drained, none in play mode. C: determinism/scripts/radar/radar.h; card
//! RESHAPE/inventory/port/cards/determinism-scripts-radar-radar.md. History: docs/native/history/radar.md
mod c_api;
mod events_log;
mod handler_install;
mod lua_export;
mod state;
mod types;
