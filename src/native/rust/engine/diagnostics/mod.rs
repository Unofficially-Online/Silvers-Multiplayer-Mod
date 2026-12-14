//! Watches, traces, censuses and status rows for investigations (src/native/engine/diagnostics).
//! A module of this folder is `pub mod <name>;` below, its files in `<name>/` (docs/NATIVE-RUST.md).

// Subfolders.
pub mod census;
pub mod traces;
pub mod watches;

// Modules (one line each, sorted).
pub mod crash_note;
pub mod mem_count;
pub mod status_row;
