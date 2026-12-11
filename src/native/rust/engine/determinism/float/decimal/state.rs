//! What decimal keeps. Armed, checked and restored on the UI and gate threads; `any`, the page and the originals
//! are read by the gate's patch view on any thread; the tests set the originals, the page and the counters.
use x4::patch::CodePage;
use x4::{AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{COUNT, JUMP_BYTES, PAGE, PIN_COPY};

/// Decimal's state (C's pdec_* variables).
#[repr(C, align(16))]
pub struct State {
    /// Both entries hold our jumps.
    pub installed: Flag,
    /// The last restore put both entries back.
    pub restored: Flag,
    /// The stub page near X4's code (allocated once and kept; a test frees it and sets it NULL).
    pub page: Cell<Option<CodePage<PAGE>>>,
    /// Each entry's first bytes as X4 had them, copied at arming.
    pub original: Cell<[[u8; JUMP_BYTES]; COUNT]>,
    /// An entry may hold our bytes: the gate's patch view is on (Interlocked).
    pub any: AtomicI32,
    /// Switch tries that found a thread inside an entry.
    pub busy: Cell<u32>,
    /// Failures; the tick check stops the gate on any (Interlocked).
    pub failures: AtomicI64,
    /// What happened last: a stage or the failure's name.
    pub stage: Cell<CText>,
    /// The pins' copy of a reader's bytes (C's function-local static: one address for every pin).
    pub pin_copy: Cell<[u8; PIN_COPY]>,
}

/// The one state.
pub static STATE: State = State {
    installed: Flag::new(false),
    restored: Flag::new(false),
    page: Cell::new(None),
    original: Cell::new([[0; JUMP_BYTES]; COUNT]),
    any: AtomicI32::new(0),
    busy: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
    pin_copy: Cell::new([0; PIN_COPY]),
};
