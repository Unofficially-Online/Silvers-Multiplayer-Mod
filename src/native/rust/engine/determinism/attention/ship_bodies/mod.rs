//! Ship bodies: a ship has its physics bodies near every player, as X4 gives them near its own player.
//! X4's Ship slot 876 answers "too far" at two exits; both jump to stubs on our page that ask one more rule: is a
//! latched view point other than view point 1 the ship or within 250 km of it (X4's call, sum and constant).
//! Limits: every gate tick checks both sites; a lost site stops the gate (reason 228); off in mixed-OS games.
//! History: docs/native/history/ship_bodies.md
mod c_api;
mod lua_export;
mod near_resolve;
mod pins_verify;
mod sites_install;
mod state;
mod status_write;
mod stubs_write;
mod types;
