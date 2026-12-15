//! Everything that makes two PCs compute the same world (src/native/engine/determinism).
//! A module of this folder is `pub mod <name>;` below, its files in `<name>/` (docs/NATIVE-RUST.md).

// Subfolders.
pub mod attention;
pub mod creation;
pub mod flight;
pub mod float;
pub mod navigation;
pub mod physics;
pub mod random;
pub mod scripts;
pub mod threads;

// Modules (one line each, sorted).
mod cut_rows;
pub(crate) mod move_cost;
mod step_checks;
