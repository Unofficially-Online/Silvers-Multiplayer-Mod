//! Player colours: every other player, its figure on foot and its fleet in that player's colour on this PC.
//! Three X4 entries jump to our hooks through a near page: the HUD's relation answer (GetRelationStatus4), Anark's
//! getElapsedTime (our chunk goes into a target system's own Lua once) and the map and radar icon colour.
//! Turn on: native_gate_player_colours (default; needs player_groups and UI replay). Display only.
//! Limits: a failed chunk refuses the HUD part for the session (X4's colours stay).
//! History: docs/native/history/player_colours.md
mod c_api;
mod codes_find;
mod environment_verify;
mod hooks_install;
mod hooks_restore;
mod icons_resolve;
mod lua_export;
mod patched_filter;
mod pins_verify;
mod relations_resolve;
mod set_decode;
mod state;
mod status_write;
mod types;
