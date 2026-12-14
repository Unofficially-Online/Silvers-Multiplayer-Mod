//! Pilot death: a slot ship's death, a spacesuit and a respawn, instead of the end of the session. Every
//! slot's death, airlock exit and way home run alike on every client; X4's player-only paths reach the player
//! they belong to. Turn on: native_gate_pilot_death, _pilot_death_suit = true, _pilot_respawn = 300 ticks
//! (session defaults). Ported in parts: here the pins, the failure and the events' text, the causes of a
//! death, the guard with every site's install and restore, the PILOT_DEATH_STATUS row and the Lua methods;
//! X4's numbers, the slot's death record, the whole state (pilot_join_modules, pilot_start, the view points
//! and the tests read it by name) and the other parts stay C in both builds (pilot_death/types.h, c_shared.h,
//! c_kept_*.h). C twin: players/slots/pilot_death.h. History: docs/native/history/pilot_death.md

pub mod c_api;

mod autopilot_bar;
mod cause_note;
mod computer_forward;
mod computer_sites;
mod entry_hooks;
mod entry_sites;
mod guard_install;
mod kinds;
mod lua_export;
mod pins_verify;
mod scan;
mod status_write;
mod suit_kit;
mod suit_launch;
mod suit_wares;
mod types;
mod x4_needs;
mod zone;
