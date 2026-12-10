//! Join: hot join. The running clients write a join save and a package at a step T; a joiner loads both and at its
//! admission writes the session's state back. In Rust so far: PORD, the joiner's drop of the Path orders its load
//! queued in X4's pathing manager (and the count of the session's at T). Kept C: every other part of
//! session/join/join/ (records, tables, state, capture, package, files, pins, saver, writer, the joiner's import,
//! jobs, boot events, load, admission, status). History: docs/native/history/join.md
mod c_api;
mod orders_text;
mod orders_walk;
mod state;

pub use orders_text::write_classes;
pub use orders_walk::{Classes, walk_orders};
pub use state::STATE;
