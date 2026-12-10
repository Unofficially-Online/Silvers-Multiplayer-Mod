//! What Script RNG hooks keep: the join mute (session/join/join.h writes the keyword and reads the count). Every
//! other variable the hooks read or write is the script RNG's (imports).
use x4::{AtomicI32, AtomicI64};

/// The join mute (C's script_rng_hooks.h statics; interlocked).
#[repr(C, align(16))]
pub struct State {
    /// The event keyword an MD cue does not hear while a hot joiner is between its load and its admission (0 none).
    pub mute_keyword: AtomicI32,
    /// Cue checks skipped by the mute.
    pub muted: AtomicI64,
}

/// The one State.
pub static STATE: State = State { mute_keyword: AtomicI32::new(0), muted: AtomicI64::new(0) };
