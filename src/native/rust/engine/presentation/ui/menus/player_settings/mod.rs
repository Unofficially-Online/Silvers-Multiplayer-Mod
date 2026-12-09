//! Player settings per slot (presentation/ui/menus/player_settings.h): in factions mode each player keeps its own
//! paint, clothing, logo, wares and waits. Slot k's values live in a side table; X4's three readers, hooked at
//! their entries through stubs on a near page, answer slot k's values for slot k's faction; for the length of a
//! scope X4's player's fields hold slot k's values, and four getters by faction ID read "player" as this client's
//! slot faction in its menus. Part of the UI replay's faction family (players/factions/ui_faction).
mod answers_resolve;
pub mod c_api;
mod hooks_install;
mod hooks_restore;
mod hooks_verify;
mod lua_export;
mod pins_verify;
mod receipt_write;
mod scopes_restore;
mod scopes_write;
mod settings_arm;
mod state;
mod status_write;
mod stubs_encode;
mod tables_write;
mod types;
mod world_read;
