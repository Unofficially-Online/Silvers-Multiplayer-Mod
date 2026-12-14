//! What the guard keeps: X4's hand-over, the stub page, whether the sites are ours, the stage and the
//! counters (installed once from the gate's start on the UI thread; the guard runs on any thread: counters
//! interlocked).
use core::ffi::c_int;
use x4::patch::CodePage;
use x4::{AtomicI64, CText, Cell};

use super::types::{HandFn, PAGE};

/// The module's state (C's file-scope variables, in C's order).
#[repr(C, align(16))]
pub struct State {
    /// X4's hand-over 0x719e90 (a test's stand-in after install).
    pub original: Cell<Option<HandFn>>,
    /// The page of the four stubs (made once, kept for X4's life).
    pub stubs: Cell<Option<CodePage<PAGE>>>,
    /// 1 while every site calls its stub.
    pub installed: Cell<c_int>,
    /// Where the install stands: "idle", "image", "site", "page", "stubs", "cas", "installed", "removed".
    pub stage: Cell<CText>,
    /// Calls with a player, handed to X4.
    pub passed: AtomicI64,
    /// Calls without one, handed nothing.
    pub skipped: AtomicI64,
}

/// The one state.
pub static STATE: State = State {
    original: Cell::new(None),
    stubs: Cell::new(None),
    installed: Cell::new(0),
    stage: Cell::new(CText::of(c"idle")),
    passed: AtomicI64::new(0),
    skipped: AtomicI64::new(0),
};
