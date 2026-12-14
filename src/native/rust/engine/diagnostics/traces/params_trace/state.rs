//! The parameters trace is private to the UI thread. The gate and its tests share the C words and counters.
use super::trace::{ACTORS, Trace};

/// The call's provenance, selected buffer and the raw result of the update.
#[derive(Clone, Copy, Default)]
pub struct Record {
    /// Caller offset in the pinned image, or zero outside it.
    pub source: u64,
    /// Game time bits from the calling thread.
    pub time: u64,
    /// RNG word sampled at entry.
    pub rng_before: u64,
    /// The same RNG word sampled at return.
    pub rng_after: u64,
    /// Parameter slot index or minus one for an unknown address.
    pub destination: i32,
    /// Base flag passed through to the original.
    pub base: u32,
    /// View selector from the calling thread.
    pub view: u32,
    /// First 24 words of the destination after the update.
    pub values: [u32; 24],
    /// Four bytes of flags read after the values.
    pub flags: [u8; 4],
}

/// The fixture ships' diagnostic state.
#[repr(C, align(16))]
pub struct State {
    /// Written by the UI thread in the observer, read there by gate.params.
    pub traces: [Trace<Record>; ACTORS],
}

/// No parameter updates have been recorded at startup.
pub static STATE: State = State {
    traces: [const {
        Trace::new(Record {
            source: 0,
            time: 0,
            rng_before: 0,
            rng_after: 0,
            destination: 0,
            base: 0,
            view: 0,
            values: [0; 24],
            flags: [0; 4],
        })
    }; ACTORS],
};
