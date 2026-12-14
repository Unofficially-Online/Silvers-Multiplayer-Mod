//! What ship sound keeps: the mode and slots (the main thread: arm, check, restore), the active flag the wrapper
//! reads on any thread, the wrapper's counters (any thread, atomic as C's Interlocked), the main thread's counts
//! per admitted step, the tests' seam and the stage.
use core::ffi::c_int;
use core::sync::atomic::{AtomicI32, AtomicI64};

use x4::{CText, Cell};

use super::c_api::SoundFn;
use super::types::VTABLE_COUNT;

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// MODE_OFF, MODE_SPLIT or MODE_OBSERVE.
    pub mode: Cell<c_int>,
    /// The slots point at the wrapper.
    pub installed: Cell<c_int>,
    /// The stop gave every slot back.
    pub restored: Cell<c_int>,
    /// Per ship class: its slot holds the wrapper.
    pub swapped: Cell<[u8; VTABLE_COUNT]>,
    /// The wrapper swaps words (any thread reads it).
    pub active: AtomicI32,
    /// Calls of the wrapper.
    pub calls: AtomicI64,
    /// Calls that drew.
    pub drew: AtomicI64,
    /// Draws in all.
    pub draws: AtomicI64,
    /// Calls whose draws actor_all could not count.
    pub unknown: AtomicI64,
    /// Calls on another thread than the main one.
    pub foreign: AtomicI64,
    /// The private words' counter.
    pub counter: AtomicI64,
    /// Exceptions out of X4's start, or a failed tick check.
    pub failures: AtomicI64,
    /// The admitted step the frame counts are of (u64::MAX: none).
    pub tick: Cell<u64>,
    /// Calls in that step (the main thread).
    pub frame_calls: Cell<u64>,
    /// Calls that drew in that step.
    pub frame_drew: Cell<u64>,
    /// Draws in that step.
    pub frame_draws: Cell<u64>,
    /// Tests only: in place of X4's start (None runs X4's).
    pub original_override: Cell<Option<SoundFn>>,
    /// What the module did last ("idle", "armed", "pins", "slot", "exception", ...).
    pub stage: Cell<CText>,
}

/// The one state.
pub static STATE: State = State {
    mode: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    swapped: Cell::new([0; VTABLE_COUNT]),
    active: AtomicI32::new(0),
    calls: AtomicI64::new(0),
    drew: AtomicI64::new(0),
    draws: AtomicI64::new(0),
    unknown: AtomicI64::new(0),
    foreign: AtomicI64::new(0),
    counter: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    tick: Cell::new(u64::MAX),
    frame_calls: Cell::new(0),
    frame_drew: Cell::new(0),
    frame_draws: Cell::new(0),
    original_override: Cell::new(None),
    stage: Cell::new(CText::of(c"idle")),
};
