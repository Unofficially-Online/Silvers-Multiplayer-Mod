//! Everything the module keeps, in C's statics' types (tests and the join read them by their C names through
//! c_api.rs). Owners: the UI thread arms; the simulation (frame) thread's shots write the counters, ordinals and
//! the frame's shots; the main thread checks and restores; failures, hold and held are Interlocked.
use x4::{AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::*;

/// The module's state (C's wfire_* statics).
#[repr(C, align(16))]
pub struct State {
    /// Both entries lead to our hook (until the restore put them back).
    pub installed: Flag,
    /// The stop put every entry back.
    pub restored: Flag,
    /// Bit i: entry i holds our hook.
    pub swapped: Cell<u32>,
    /// Keyed shots since arming.
    pub keyed: Cell<u64>,
    /// Shots outside an admitted frame (X4's own word).
    pub native: Cell<u64>,
    /// Shots of a weapon without a portable key, or without a thread word.
    pub unmapped: Cell<u64>,
    /// The tick `frame_keyed` counts (u64::MAX: none yet).
    pub tick: Cell<u64>,
    /// Keyed shots of that tick.
    pub frame_keyed: Cell<u64>,
    /// Ordinal lookups that found no slot.
    pub table_full: Cell<u64>,
    /// Failures (Interlocked): an unwound shot or a failed check; one stops the gate.
    pub failures: AtomicI64,
    /// The last stage, or why arming or a check failed.
    pub stage: Cell<CText>,
    /// Per weapon key: its shots in the current tick.
    pub ordinals: [Ordinal; ORDINALS],
    /// The frame's first keyed shots.
    pub frame_shots: [FrameShot; FRAME_SHOTS],
    /// The join hold: while set no shot is made (session/join writes it).
    pub hold: AtomicI32,
    /// Shots held (Interlocked).
    pub held: AtomicI64,
}

/// The one instance.
pub static STATE: State = State {
    installed: Flag::new(false),
    restored: Flag::new(false),
    swapped: Cell::new(0),
    keyed: Cell::new(0),
    native: Cell::new(0),
    unmapped: Cell::new(0),
    tick: Cell::new(u64::MAX),
    frame_keyed: Cell::new(0),
    table_full: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
    ordinals: [const { Ordinal::zero() }; ORDINALS],
    frame_shots: [const { FrameShot::zero() }; FRAME_SHOTS],
    hold: AtomicI32::new(0),
    held: AtomicI64::new(0),
};
