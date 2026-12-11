//! The modules of src/native/engine/session/join.
//! A module of this folder is `pub mod <name>;` below, its files in `<name>/` (docs/NATIVE-RUST.md).

// Modules (one line each, sorted).
pub mod deflate;
#[allow(clippy::module_inception)] // the C module session/join/join (join.h and its folder join/)
pub mod join;
pub mod join_body;
pub mod join_ids;
pub mod join_passes;
pub mod join_pctl;
pub mod join_precise;
pub mod join_sref;
pub mod join_world;
