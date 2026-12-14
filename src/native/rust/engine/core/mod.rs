//! The gate core: the frame hold, ticks, seeds, scope flags (src/native/engine/core).
//! A module of this folder is `pub mod <name>;` below, its files in `<name>/` (docs/NATIVE-RUST.md).

// Subfolders.
pub mod cpu_home;
pub mod net;

// Modules (one line each, sorted).
pub mod gate;
pub mod gate_common;
pub mod gate_exports;
pub mod gate_lua_abi;
pub mod gate_lua_inputs;
pub mod gate_lua_misc;
pub mod gate_lua_wire;
pub mod gate_timing;
pub mod scope_flags;
pub mod seed;
pub mod seed_core;
pub mod sha256;
pub mod tick;
pub mod tick_rate;
pub mod timer_resolution;
