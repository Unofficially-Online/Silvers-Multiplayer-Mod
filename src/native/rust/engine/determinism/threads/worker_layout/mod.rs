//! Worker layout: X4's pathing batches and Jolt's concurrency laid out as for W job threads on every PC. X4 sizes
//! both from the PC's own thread count, so PCs with other CPUs put the same ships into other batches and part
//! within ticks; before the world's first pathing pass the batches are made anew for W, and Jolt's concurrency
//! entry answers W while armed. A batch already holding an agent, or the entry changed, stops the gate (224).
//! On in every session with 30 (native_gate_worker_layout). C twin: determinism/threads/worker_layout.h.

pub mod c_api;

mod batches_apply;
mod batches_verify;
mod entry_restore;
mod layout_compute;
mod lua_export;
mod pins_verify;
mod state;
mod status_write;
mod step_verify;
mod types;
mod workers_arm;
