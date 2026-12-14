//! What warp RNG keeps. The arming, the dispatch and its counters run on the UI thread (the MoveWorker); the
//! constructor's notes come from any thread (the poster and frame tables under one lock, their counts
//! interlocked); `active`, `calls`, `failures` and the row count are interlocked as C's.
use x4::c::Opaque;
use x4::sync::SrwLock;
use x4::{AtomicI32, AtomicI64, CText, Cell};

use super::types::{
    CtorFn, DispatchFn, FRAMES, FrameNote, GtrtFn, ORDINALS, OrdinalSlot, POSTERS, Poster, RING, WATCH_RING,
    WarpRow, WatchRecord,
};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The gate poster's ship and gate at its construction, stored by the constructor's entry (C's wr_regs;
    /// x4::register_note! writes them, so they stay two adjacent 8-byte words).
    pub regs: Cell<[Opaque; 2]>,
    /// OFF, SPLIT or OBSERVE.
    pub mode: Cell<i32>,
    /// 1 while the Dispatch slot holds our hook.
    pub installed: Cell<i32>,
    /// 1 once the stop gave the slot and the constructor back.
    pub restored: Cell<i32>,
    /// 1 while the constructor's prologue jumps to the thunk.
    pub ctor_installed: Cell<i32>,
    /// 1 while armed (C's volatile LONG, set with InterlockedExchange).
    pub active: AtomicI32,
    /// Every dispatch through the hook.
    pub calls: AtomicI64,
    /// Dispatches that unwound, or a lost entry or pin (stop 143).
    pub failures: AtomicI64,
    /// Rows written (warp and watch).
    pub rows: AtomicI64,
    /// Constructions noted.
    pub constructed: AtomicI64,
    /// Admitted dispatches that found their poster's note.
    pub attributed: Cell<u64>,
    /// The constructor's first 8 bytes as X4 has them.
    pub ctor_original_word: Cell<u64>,
    /// The same with the jump to the thunk.
    pub ctor_patched_word: Cell<u64>,
    /// Who constructed each event, by its address's slot.
    pub posters: Cell<[Poster; POSTERS]>,
    /// The lock of the poster and frame tables (any thread).
    pub poster_lock: SrwLock,
    /// Tests only: the constructor in place of the thunk's.
    pub ctor_override: Cell<Option<CtorFn>>,
    /// Dispatches in admitted frames on the UI thread.
    pub admitted: Cell<u64>,
    /// Dispatches on a keyed word.
    pub keyed: Cell<u64>,
    /// Admitted dispatches whose listener has no portable key.
    pub unmapped: Cell<u64>,
    /// Dispatches on another thread (native).
    pub foreign: Cell<u64>,
    /// Dispatches outside admitted frames (native).
    pub outside: Cell<u64>,
    /// Admitted dispatches the ordinal table had no slot for.
    pub full: Cell<u64>,
    /// Dispatches that drew.
    pub drew: Cell<u64>,
    /// Generator steps of every dispatch that drew.
    pub draws: Cell<u64>,
    /// Dispatches whose steps were not known.
    pub unknown: Cell<u64>,
    /// The tick the ordinal table belongs to.
    pub tick: Cell<u64>,
    /// The per-tick ordinal table.
    pub slots: Cell<[OrdinalSlot; ORDINALS]>,
    /// The rows.
    pub ring: Cell<[WarpRow; RING]>,
    /// Tests only: the dispatch in place of X4's.
    pub original_override: Cell<Option<DispatchFn>>,
    /// Why the arming or the check refused, or "armed".
    pub stage: Cell<CText>,
    /// Tests only: GetTransformRelativeTo in place of X4's.
    pub gtrt_override: Cell<Option<GtrtFn>>,
    /// 1 when GetTransformRelativeTo was pinned at the arming (the watch's own/up and rel only then).
    pub gtrt_ok: Cell<i32>,
    /// The watch records.
    pub watch_ring: Cell<[WatchRecord; WATCH_RING]>,
    /// The gate poster's frame notes, by the event's slot.
    pub frames: Cell<[FrameNote; FRAMES]>,
    /// Watch records written.
    pub watches: AtomicI64,
    /// Frame notes taken.
    pub framed: AtomicI64,
    /// 1 when the poster's block was pinned at the arming (frames are taken only then).
    pub frame_ok: Cell<i32>,
}

/// The one state.
pub static STATE: State = State {
    regs: Cell::new([Opaque::NULL; 2]),
    mode: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    ctor_installed: Cell::new(0),
    active: AtomicI32::new(0),
    calls: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    rows: AtomicI64::new(0),
    constructed: AtomicI64::new(0),
    attributed: Cell::new(0),
    ctor_original_word: Cell::new(0),
    ctor_patched_word: Cell::new(0),
    posters: Cell::new([Poster::ZERO; POSTERS]),
    poster_lock: SrwLock::new(),
    ctor_override: Cell::new(None),
    admitted: Cell::new(0),
    keyed: Cell::new(0),
    unmapped: Cell::new(0),
    foreign: Cell::new(0),
    outside: Cell::new(0),
    full: Cell::new(0),
    drew: Cell::new(0),
    draws: Cell::new(0),
    unknown: Cell::new(0),
    tick: Cell::new(u64::MAX),
    slots: Cell::new([OrdinalSlot::ZERO; ORDINALS]),
    ring: Cell::new([WarpRow::ZERO; RING]),
    original_override: Cell::new(None),
    stage: Cell::new(CText::of(c"idle")),
    gtrt_override: Cell::new(None),
    gtrt_ok: Cell::new(0),
    watch_ring: Cell::new([WatchRecord::ZERO; WATCH_RING]),
    frames: Cell::new([FrameNote::ZERO; FRAMES]),
    watches: AtomicI64::new(0),
    framed: AtomicI64::new(0),
    frame_ok: Cell::new(0),
};
