//! What input feedback keeps: the hook (the game's thread at install and restore; kept C writes the page, the
//! entry's jump and installed), the tests' seams, the worker's counters (any thread, atomic as C's Interlocked)
//! and the row ring (written on the UI thread, read on the main thread).
use core::ffi::c_int;
use core::sync::atomic::AtomicI64;

use x4::{Address, CText, Cell};

use super::c_api::{OwnerTest, WordTest, WorkerFn};
use super::types::{FeedbackRow, ROWS};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The near page: the stub to the kept worker entry, the trampoline (kept C allocates it once).
    pub page: Cell<Address>,
    /// The worker entry's jump to the stub (kept C's install writes it).
    pub patched: Cell<[u8; 5]>,
    /// The entry jumps to us.
    pub installed: Cell<c_int>,
    /// Why the hook is off ("off", "pins", "page", "entry", "restore"), "-" while on.
    pub why: Cell<CText>,
    /// Tests: X4's worker in place of the trampoline.
    pub original_test: Cell<Option<WorkerFn>>,
    /// Tests: the call's slot.
    pub owner_test: Cell<Option<OwnerTest>>,
    /// Tests: the thread's simulation word.
    pub word_test: Cell<Option<WordTest>>,
    /// Calls of the input's own client.
    pub own: AtomicI64,
    /// Calls held: another player's input, or a catch-up.
    pub held: AtomicI64,
    /// Calls passed as they came: not a replayed input.
    pub passed: AtomicI64,
    /// Voice lines left out in a session.
    pub voiced: AtomicI64,
    /// Calls in which the worker drew from the thread's word.
    pub drew: AtomicI64,
    /// The row ring.
    pub rows: [FeedbackRow; ROWS],
    /// Rows written (the next row's number).
    pub rows_written: AtomicI64,
    /// Rows read into the text (the main thread).
    pub rows_read: Cell<i64>,
}

/// The one state.
pub static STATE: State = State {
    page: Cell::new(Address::new(0)),
    patched: Cell::new([0; 5]),
    installed: Cell::new(0),
    why: Cell::new(CText::of(c"off")),
    original_test: Cell::new(None),
    owner_test: Cell::new(None),
    word_test: Cell::new(None),
    own: AtomicI64::new(0),
    held: AtomicI64::new(0),
    passed: AtomicI64::new(0),
    voiced: AtomicI64::new(0),
    drew: AtomicI64::new(0),
    rows: [const { FeedbackRow::new() }; ROWS],
    rows_written: AtomicI64::new(0),
    rows_read: Cell::new(0),
};
