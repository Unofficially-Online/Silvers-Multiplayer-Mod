//! Everything the module keeps: one `State`, parts by concern, in C's types (C tests, core/gate.c and the join
//! code read and write them by their C names through c_api.rs).
//!
//! Owners: the boot thread installs and the stop restores the entry; everything else runs on the frame thread in
//! admitted frames (X4's timer calls arrive there); `failures` is also counted by a __finally on any unwinding
//! thread (atomic). Never a `&mut` into the state.
use x4::{AtomicU64, CText, Cell, Flag};

use super::types::*;

/// The patched entry (C's attention_install / attention_restore statics). Boot thread and the stop.
#[repr(C)]
pub struct Entry {
    /// The entry's first 8 bytes as X4 has them.
    pub original_word: Cell<u64>,
    /// The same 8 bytes with our jump to the thunk's dispatch.
    pub patched_word: Cell<u64>,
    /// Our word is in X4's entry.
    pub installed: Flag,
    /// The stop put X4's word back.
    pub restored: Flag,
    /// Boot option: fixture actors' draws are seeded.
    pub seeded: Flag,
    /// Boot option: an actor's first admitted call refreshes at once.
    pub initial: Flag,
}
x4::cell_struct!(Entry { original_word, patched_word, installed, restored, seeded, initial });

/// The battle fixture's actors (Windows only in C). Frame thread.
#[repr(C)]
pub struct Fixture {
    /// Each actor's last refresh.
    pub samples: [Sample; ACTOR_SLOTS],
    /// 1 once an actor's first admitted call has set its due (the join code rebuilds it).
    pub initialized: Cell<[u32; ACTOR_SLOTS]>,
    /// Actors whose due was set so far.
    pub inits: Cell<u32>,
    /// Fixture actors' calls.
    pub calls: Cell<u64>,
}
x4::cell_struct!(Fixture { samples, initialized, inits, calls });

/// Every other object with a portable key (C's attention_all_* statics). Frame thread.
#[repr(C)]
pub struct Objects {
    /// Keys seen, open addressing, insert-only (the join code rebuilds and reads it).
    pub keys: Cell<[u64; KEYS_MAX]>,
    /// Keys in `keys`.
    pub key_count: Cell<u32>,
    /// Runtime IDs of objects without a portable key, open addressing.
    pub unmapped_ids: Cell<[u64; UNMAPPED_MAX]>,
    /// Entries in `unmapped_ids`.
    pub unmapped_id_count: Cell<u32>,
    /// Armed before the first admitted frame (C's int).
    pub armed: Flag,
    /// The last step of arming, or the last failure ("tls", "table").
    pub stage: Cell<CText>,
    /// Keyed calls.
    pub calls: Cell<u64>,
    /// Keys' first calls (their due set one step back).
    pub inits: Cell<u64>,
    /// Calls of objects without a portable key.
    pub unmapped_calls: Cell<u64>,
    /// The tick of the first key's first call.
    pub first_tick: Cell<u64>,
    /// The tick `frame_calls` and `frame_inits` belong to.
    pub tick: Cell<u64>,
    /// Keyed calls in `tick`.
    pub frame_calls: Cell<u64>,
    /// First calls in `tick`.
    pub frame_inits: Cell<u64>,
}
x4::cell_struct!(Objects {
    keys,
    key_count,
    unmapped_ids,
    unmapped_id_count,
    armed,
    stage,
    calls,
    inits,
    unmapped_calls,
    first_tick,
    tick,
    frame_calls,
    frame_inits
});

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The patched entry.
    pub entry: Entry,
    /// The fixture actors.
    pub fixture: Fixture,
    /// Every other object.
    pub objects: Objects,
    /// Failed or unwound calls, both paths (stop reason 54); plain increments and Interlocked ones, as in C.
    pub failures: AtomicU64,
}

/// The module's state. The two key tables (2 MiB) are zero at load, as C's statics.
pub static STATE: State = State {
    entry: Entry {
        original_word: Cell::new(0),
        patched_word: Cell::new(0),
        installed: Flag::new(false),
        restored: Flag::new(false),
        seeded: Flag::new(false),
        initial: Flag::new(false),
    },
    fixture: Fixture {
        samples: [const { Sample::zero() }; ACTOR_SLOTS],
        initialized: Cell::new([0; ACTOR_SLOTS]),
        inits: Cell::new(0),
        calls: Cell::new(0),
    },
    objects: Objects {
        keys: Cell::new([0; KEYS_MAX]),
        key_count: Cell::new(0),
        unmapped_ids: Cell::new([0; UNMAPPED_MAX]),
        unmapped_id_count: Cell::new(0),
        armed: Flag::new(false),
        stage: Cell::new(CText::of(c"idle")),
        calls: Cell::new(0),
        inits: Cell::new(0),
        unmapped_calls: Cell::new(0),
        first_tick: Cell::new(0),
        tick: Cell::new(u64::MAX),
        frame_calls: Cell::new(0),
        frame_inits: Cell::new(0),
    },
    failures: AtomicU64::new(0),
};
