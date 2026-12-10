//! Timed sweep: an object's timed influences are swept only by simulation reads, the same on every PC.
//! X4 deletes expired influences at the first read after a sweep falls due; the render reads what one client
//! sees, so a due sweep in a client's own scope is skipped (on) or made and rowed (observe), and the
//! simulation's sweeps go into an order-free hash. X4 enters through a jump at its sweep's entry: that hook, its
//! pins, page and arming stay C (c_kept.h), as do the observed rows' ring and its lock (c_shared_ring.h,
//! c_kept_row.h). On in every session: native_gate_timed_sweep. History: docs/native/history/timed_sweep.md
mod c_api;
mod lua_export;
mod scope_resolve;
mod state;
mod status_write;
mod sweep_apply;
mod types;

pub use state::STATE;
