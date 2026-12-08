//! View points: attention from a deterministic set of view points (one per player's ship) instead of each client's
//! camera. The Rust port of determinism/attention/view_points, selected with build_native_gate.py --rust-view-points.
//! Same behaviour, same state (C names), same status row; the C module stays the default.
//! History: docs/native/history/view_points.md.
#![no_std]
#![deny(unsafe_code)]
// safe Rust; the exceptions are #[unsafe(no_mangle)] names and the neighbours' signatures
// The port keeps the C module's branch structure line for line, so the two read side by side.
#![allow(clippy::collapsible_if, clippy::if_same_then_else)]

mod evaluate;
pub mod exports;
mod filters;
mod install;
mod latch;
mod neighbours;
mod phantoms;
mod rows;
mod sites;
pub mod state;
mod status;
