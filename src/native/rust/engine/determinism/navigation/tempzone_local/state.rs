//! What temporary zones local keeps. Arming and restore on the UI thread; the counters, the hand-over and the
//! course mark by any thread (interlocked); the test hooks set by the C tests only.
use x4::patch::CodePage;
use x4::{AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{CALLERS, CreateFn, FINDERS, JUMP_BYTES, LocalFn, PAGE_BYTES, StampFn};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The hooks answer only while this is 1 (interlocked; the restore clears it first).
    pub on: AtomicI32,
    /// Both entries are ours (UI thread at arming and restore).
    pub installed: Flag,
    /// Why the last arming stopped, "-" when it did not (UI thread).
    pub why: Cell<CText>,
    /// The stubs' page near the image, found at the first arming, never freed.
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// CreateTempZone's patched entry: `jmp rel32` to its stub (UI thread at arming).
    pub create_patched: Cell<[u8; JUMP_BYTES]>,
    /// The stamp's patched entry: `jmp rel32` to its stub (UI thread at arming).
    pub stamp_patched: Cell<[u8; JUMP_BYTES]>,
    /// The counters (interlocked, any thread).
    pub counts: Counts,
    /// The thread whose GetZoneAt's find was answered as none here: its next create is this client's own (0: none).
    pub handoff: AtomicI32,
    /// The sector the last own GetZoneAt was handed, as a runtime ID (the menus' "is the course this object").
    pub course_sector: AtomicI64,
    /// How many own GetZoneAt answers handed the sector back.
    pub course_sequence: AtomicI64,
    /// What the C tests replace (all empty in the game).
    pub tests: TestHooks,
}

/// The counters of the hooked calls (interlocked, any thread).
#[repr(C)]
pub struct Counts {
    /// This client's own creates by caller (and the objective route's in any context).
    pub local_creates: [AtomicI64; CALLERS],
    /// Stamps of FindZoneAt's lookups for this client skipped.
    pub stamps_skipped: AtomicI64,
    /// The simulation's creates (X4's, counted while on).
    pub sim_creates: AtomicI64,
    /// The gate tick of the last own create.
    pub last_tick: AtomicI64,
    /// The caller of the last own create (-1: none yet).
    pub last_caller: AtomicI32,
    /// Temporary zones found for a course and answered as none, by finder.
    pub found: [AtomicI64; FINDERS],
}

/// What the C tests replace: X4's two functions, the caller test, the objective flag and the finder.
#[repr(C)]
pub struct TestHooks {
    /// Replaces X4's CreateTempZone.
    pub create: Cell<Option<CreateFn>>,
    /// Replaces X4's zone stamp.
    pub stamp: Cell<Option<StampFn>>,
    /// Replaces the stack test of "this client's own call".
    pub local: Cell<Option<LocalFn>>,
    /// Whether the objective route's return is on the stack (with `local`).
    pub objective: Cell<i32>,
    /// FindZoneAt's caller (with `local`).
    pub finder: Cell<u32>,
}

/// The module's one state.
pub static STATE: State = State {
    on: AtomicI32::new(0),
    installed: Flag::new(false),
    why: Cell::new(CText::of(c"-")),
    page: Cell::new(None),
    create_patched: Cell::new([0; JUMP_BYTES]),
    stamp_patched: Cell::new([0; JUMP_BYTES]),
    counts: Counts {
        local_creates: [const { AtomicI64::new(0) }; CALLERS],
        stamps_skipped: AtomicI64::new(0),
        sim_creates: AtomicI64::new(0),
        last_tick: AtomicI64::new(0),
        last_caller: AtomicI32::new(-1),
        found: [const { AtomicI64::new(0) }; FINDERS],
    },
    handoff: AtomicI32::new(0),
    course_sector: AtomicI64::new(0),
    course_sequence: AtomicI64::new(0),
    tests: TestHooks {
        create: Cell::new(None),
        stamp: Cell::new(None),
        local: Cell::new(None),
        objective: Cell::new(0),
        finder: Cell::new(0),
    },
};

/// The hooks answer now (C's `InterlockedCompareExchange(&tzl_on, 0, 0)`).
pub fn is_on() -> bool {
    STATE.on.load(x4::Ordering::SeqCst) != 0
}

/// Record why the arming stopped.
pub fn why_set(why: &'static core::ffi::CStr) {
    STATE.why.set(CText::of(why));
}
