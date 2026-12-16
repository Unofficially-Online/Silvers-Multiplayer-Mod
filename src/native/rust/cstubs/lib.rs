//! Unit tests only (a dev-dependency of `engine`, never in the gate's library): one stand-in per C function the
//! core crate `x4` imports from the gate's C remainder, so `cargo test -p engine` links without the C unit. The list
//! is not kept by hand: build.rs reads every `unsafe extern "C"` block under x4/src and writes a stand-in for each
//! C-remainder name (`x4...` / `crypto_...`, minus labels the core defines in its own asm). A stand-in that is called
//! panics with its C name (the test binary then aborts: a test of pure logic never calls C); an argument-free C flag
//! (`fn x4c_row_widest() -> c_int`) answers 0, as a flag C never set.
//! The engine's own C imports (`c_api!` imports and `c_vars`) are stood in by the macro itself under `cfg(test)`.
#![no_std]

include!(concat!(env!("OUT_DIR"), "/stubs.rs"));
