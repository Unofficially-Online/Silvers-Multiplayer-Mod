//! Order drag (presentation/ui/menus/order_drag.h): an order dragged on the map is drawn under its player's
//! mouse, on that player's client only. X4's order location function (UI callers only) is hooked at its entry and
//! answers the dragged order with the place under the mouse; presentation only, nothing reaches the simulation.
pub mod c_api;
mod drag_set;
mod entry_install;
mod entry_restore;
mod location_resolve;
mod lua_export;
mod state;
mod types;
