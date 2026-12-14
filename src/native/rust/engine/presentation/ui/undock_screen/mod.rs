//! Undock screen (presentation/ui/undock_screen.h): a player's undock, stand-up and sit-down change only that
//! player's own screen. X4 raises these UI events and game-plan changes wherever its code runs, and the gate runs
//! it on every PC; here they pass only on the PC of the slot whose scope is open (none: slot 1), elsewhere they
//! are held and counted. The UI's Lua event raise is hooked at its entry (a stub and a trampoline on the slots'
//! near page), the UI controller's three game-plan entries in its second vtable. The simulation is untouched.
pub mod c_api;
mod hooks_install;
mod hooks_restore;
mod lua_export;
mod pins_verify;
mod plans_filter;
mod raises_filter;
mod state;
mod status_write;
mod types;
