//! What the interrupt hooks keep. The rows, the per-actor sequences and the seed count are written on the UI
//! thread (the observers refuse other threads before a row); interrupt_failures is interlocked (every observer
//! of the engine counts into it, any thread); the patch words and flags are written at the boot and the stop.
//! C-named fields are test-visible.
use x4::{AtomicI64, Cell};

use super::types::{ACTOR_CAPACITY, LIMIT, Sample};

/// The rows, the patch and the keyed sequences (C's interrupt.h statics).
#[repr(C, align(16))]
pub struct State {
    /// The rows since the last drain (C's interrupt_samples).
    pub samples: Cell<[Sample; LIMIT]>,
    /// Rows in `samples` (C's interrupt_count).
    pub count: Cell<u32>,
    /// Rows ever written (C's interrupt_calls).
    pub calls: Cell<u64>,
    /// The run-range entry's 8 bytes as X4 has them (C's interrupt_original_word).
    pub original_word: Cell<u64>,
    /// The run-range entry's 8 bytes with our jump (C's interrupt_patched_word).
    pub patched_word: Cell<u64>,
    /// Every observer's failures (C's interrupt_failures; stop 68 when not 0; interlocked).
    pub failures: AtomicI64,
    /// 1 while the run-range entry jumps to our thunk (C's interrupt_installed).
    pub installed: Cell<i32>,
    /// 1 while the event slot names our hook (C's interrupt_event_installed).
    pub event_installed: Cell<i32>,
    /// 1 when the last restore put every hook back (C's interrupt_restored).
    pub restored: Cell<i32>,
    /// The keyed fixture runs' flag (C's interrupt_seeded; a stop clears it).
    pub seeded: Cell<i32>,
    /// Per actor: the tick its sequence counts in (C's interrupt_actor_tick).
    pub actor_tick: Cell<[u64; ACTOR_CAPACITY]>,
    /// Per actor: keyed runs in that tick (C's interrupt_actor_calls).
    pub actor_calls: Cell<[u64; ACTOR_CAPACITY]>,
    /// Keyed seeds handed out (C's interrupt_seeds).
    pub seeds: Cell<u64>,
}

/// The one state.
pub static STATE: State = State {
    samples: Cell::new([Sample::ZERO; LIMIT]),
    count: Cell::new(0),
    calls: Cell::new(0),
    original_word: Cell::new(0),
    patched_word: Cell::new(0),
    failures: AtomicI64::new(0),
    installed: Cell::new(0),
    event_installed: Cell::new(0),
    restored: Cell::new(0),
    seeded: Cell::new(0),
    actor_tick: Cell::new([0; ACTOR_CAPACITY]),
    actor_calls: Cell::new([0; ACTOR_CAPACITY]),
    seeds: Cell::new(0),
};
