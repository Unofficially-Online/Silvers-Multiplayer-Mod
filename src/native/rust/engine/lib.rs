//! The gate's engine in Rust: every ported module, at the path of its C twin under src/native/engine
//! (docs/NATIVE-RUST.md). Safe Rust only: every X4 address, pointer, patch and unsafe line lives in the core crate
//! `x4`. While a module's C twin exists, its `c_api.rs` is the one file that maps C names onto it.
#![no_std]
#![forbid(unsafe_code)]
// Every item, private ones included, has a doc comment: one line saying what it does (RESHAPE\PORT.md 2.1).
#![deny(missing_docs, clippy::missing_docs_in_private_items)]

// The #[test] binary links without C: stand-ins for the core's C imports (RESHAPE/state/rust-tests.md).
#[cfg(test)]
extern crate cstubs;

// `core` is the gate core folder; Rust's own core library is `::core` in this file.
pub mod core;
pub mod determinism;
pub mod diagnostics;
pub mod perf;
pub mod players;
pub mod presentation;
pub mod session;
pub mod x4;
