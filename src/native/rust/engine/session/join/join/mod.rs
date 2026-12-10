//! Join: hot join. The running clients write a join save and a package at a step T; a joiner loads both and at its
//! admission writes the session's state back. In Rust so far: PORD, the joiner's drop of the Path orders its load
//! queued in X4's pathing manager (and the count of the session's at T); the shape refresh and hold around T (every
//! compound from the poses of T through T+1); the joiner's ID map, the import observer and the package refusals; the
//! saver's Lua state and the joiner's handover. Kept C: join_load and every other part of session/join/join/ (types,
//! state, capture, package, files, pins, saver, writer, jobs, boot events, admission, status). History: docs/native/history/join.md
mod c_api;
mod handover_mark;
mod ids_map;
mod imports_observe;
mod orders_text;
mod orders_walk;
mod packages_refuse;
mod probe_keep;
mod shapes_hold;
mod shapes_reset;
mod state;

pub use orders_text::write_classes;
pub use orders_walk::{Classes, walk_orders};
pub use state::STATE;
