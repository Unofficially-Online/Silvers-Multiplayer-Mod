//! Island order: the contacts of a physics island are solved in an order every client computes alike. Jolt sorts
//! each island's contact constraints by a key built from BodyIDs, which a hot joiner or another process hands out
//! differently. Before the sort, a stub gives every constraint a key of what every client holds alike: the bodies'
//! owners by portable ID, the normal, the points. It also carries the CONSTRAINT trace (kept in C). Stop 215. On
//! in every session: native_gate_island_order = true (needs native_gate_world_identities). C twin:
//! determinism/physics/island_order.h.

pub mod c_api;

mod hook_arm;
mod hook_restore;
mod key_compute;
mod lua_export;
mod site_verify;
mod sort_hook;
mod state;
mod status_write;
mod types;
