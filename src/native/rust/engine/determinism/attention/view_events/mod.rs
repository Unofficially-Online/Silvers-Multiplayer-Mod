//! View events: a client's own view keys post no view event into the simulation. X4 posts an event on the player
//! at each switch of view (cockpit, external, target, floating), so MD ran on one client alone; the four
//! PostEvent calls of the view switches point at our filter, which releases those four events unposted.
//! Turn on: native_gate_view_events = true (session default). A pin that does not match refuses the arming.
//! History: docs/native/history/view_events.md
mod c_api;
mod events_filter;
mod lua_export;
mod module_arm;
mod sites_restore;
mod state;
mod status_write;
mod types;
