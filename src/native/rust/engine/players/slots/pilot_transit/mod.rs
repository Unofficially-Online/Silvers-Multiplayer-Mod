//! Pilot transit: X4's cockpit gate effect for players 2..N, on their own screen. X4 flashes the cockpit at a jump
//! gate or accelerator only for its own player's ship; the passing ship is noted at X4's player test (through a
//! trampoline), and in the next UI frame X4's own effect steps run for it inside slot k's presentation scope.
//! The pins, the page, the trampoline, the site's CAS, the uninstall and the tick check stay a kept C part.
//! Turn on: native_gate_pilot_present_transit = true (session default; needs native_gate_pilot_present).
//! History: docs/native/history/pilot_transit.md
mod c_api;
mod effect_apply;
mod lua_export;
mod pass_note;
mod state;
mod status_write;
