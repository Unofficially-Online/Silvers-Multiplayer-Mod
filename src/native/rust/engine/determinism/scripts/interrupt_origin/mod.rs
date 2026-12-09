//! Interrupt origin: which known X4 call started an AI interrupt run, for diagnostics.
//! An address alone proves no caller. Only nine direct calls of the run-range entry, checked byte for byte in
//! pinned functions while our AI and interrupt patches hold, get a portable caller.
//! Prepared by the NPC pilot watch and the registry origin trace; needs native_gate_ai_diag and
//! native_gate_interrupt_diag (both on in every session). Read-only. Limits: one failed check withdraws the
//! portable callers for the rest of the session. History: docs/native/history/interrupt_origin.md
mod c_api;
mod origin_read;
mod pins_verify;
mod state;
mod types;

pub use origin_read::origin_read;
pub use pins_verify::{owned, pinned, prepare};
pub use state::STATE;
pub use types::{CALLSITES, Callsite, Origin, Source};
