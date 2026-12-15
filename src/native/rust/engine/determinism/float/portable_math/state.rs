//! What portable math keeps. Armed, checked and restored on the UI and gate threads; `any` is read by the gate's
//! patch view on any thread; the tests set the page and X4's original bytes.
use x4::{Address, AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{COUNT, JUMP_BYTES, PIN_COPY};

/// Portable math's state (C's pmath_* variables).
#[repr(C, align(16))]
pub struct State {
    /// The optional float result cache, shared by the hooked threads.
    pub trig: super::trig_compute::Cache,
    /// The entries hold our jumps.
    pub installed: Flag,
    /// The last restore put every entry back.
    pub restored: Flag,
    /// X4's CRT FMA3 switch as read at arming; -1 unread.
    pub fma3: Cell<i32>,
    /// The stub page near the entries (allocated once, never freed; the tests set their own).
    pub page: Cell<Address>,
    /// Each entry's first five bytes as X4 had them.
    pub original: Cell<[[u8; JUMP_BYTES]; COUNT]>,
    /// An entry may hold our bytes: the gate's patch view is on.
    pub any: AtomicI32,
    /// The lowest RVA of the entries' first five bytes.
    pub lo: Cell<usize>,
    /// The end RVA of the entries' first five bytes.
    pub hi: Cell<usize>,
    /// The library's known-answer value at arming.
    pub kat_value: Cell<u64>,
    /// Switch tries that found a thread inside an entry's window.
    pub busy: Cell<u32>,
    /// Switch tries.
    pub attempts: Cell<u32>,
    /// Failures; the tick check stops the gate on any.
    pub failures: AtomicI64,
    /// What happened last: a stage or the failure's name.
    pub stage: Cell<CText>,
    /// The pin check's copy of one entry function (C's static buffer).
    pub copy: Cell<[u8; PIN_COPY]>,
}

/// The one state.
pub static STATE: State = State {
    trig: super::trig_compute::Cache::new(),
    installed: Flag::new(false),
    restored: Flag::new(false),
    fma3: Cell::new(-1),
    page: Cell::new(Address::NULL),
    original: Cell::new([[0; JUMP_BYTES]; COUNT]),
    any: AtomicI32::new(0),
    lo: Cell::new(0),
    hi: Cell::new(0),
    kat_value: Cell::new(0),
    busy: Cell::new(0),
    attempts: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
    copy: Cell::new([0; PIN_COPY]),
};
