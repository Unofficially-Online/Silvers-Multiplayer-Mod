//! The UI thread's velocity records. The gate reads the flags and counters in c_shared.h.
use super::trace::{ACTORS, Trace};

/// One call's caller and game time, requested velocity and controller velocities, all as raw bits.
#[derive(Clone, Copy, Default)]
pub struct Record {
    /// Caller offset in the pinned image, or zero outside it.
    pub source: u64,
    /// Game time bits from the calling thread.
    pub time: u64,
    /// Requested velocity vectors.
    pub input: [u32; 8],
    /// Controller vectors before the request.
    pub before: [u32; 8],
    /// Controller vectors after the request.
    pub after: [u32; 8],
}

/// The fixture ships' diagnostic state.
#[repr(C, align(16))]
pub struct State {
    /// Written by the UI thread in SetVelocity, read there by gate.velocity.
    pub traces: [Trace<Record>; ACTORS],
}

/// The trace tables start empty.
pub static STATE: State = State {
    traces: [const { Trace::new(Record { source: 0, time: 0, input: [0; 8], before: [0; 8], after: [0; 8] }) };
        ACTORS],
};
