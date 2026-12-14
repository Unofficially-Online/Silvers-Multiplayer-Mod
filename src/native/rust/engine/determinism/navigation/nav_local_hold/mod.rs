//! Nav local hold: this client's own view never makes X4 refresh a ship's navigation state. A refresh writes
//! simulation state whenever some thread asks for a ship's transform; one hook on X4's
//! RefreshFromPathingState holds such a call inside one of this client's own phases, as the original returns
//! when the controller is current, and the walk refreshes it at the step's time. On in every session:
//! native_gate_nav_local_hold. Stop reason 198. The whole module in Rust (parts 1 and 2): the state, the
//! hook, the original's test, the rows, the phases, the hold, the page, the entry's switch, the install, the
//! check, the restore, arming and status. C: determinism/navigation/nav_local_hold.h; card
//! RESHAPE/inventory/port/cards/determinism-navigation-nav_local_hold.md.
mod before_read;
mod c_api;
mod calls_hold;
mod entry_switch;
mod hold_arm;
mod hook_restore;
mod hook_route;
mod page_write;
mod phases_find;
mod rows_write;
mod state;
mod status_write;
mod types;

pub use state::STATE;
