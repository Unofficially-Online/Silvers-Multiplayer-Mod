//! What the UI inventory family keeps: the claimed guard entries, the open click scope's record and the counters.
//! All on the UI thread (arming, a click's scope, the guard's question); the counters are interlocked.
use core::ffi::c_char;

use x4::state::{CText, Flag};
use x4::{AtomicI64, Cell};

use super::types::{ARM_WHY_BYTES, CALLS, NO_INDEX, RECORD_MAX};

/// The counters of the status row (interlocked; tests read them).
#[repr(C)]
pub struct Counts {
    /// Drops sent as events (uiinv_drops_captured).
    pub drops_captured: AtomicI64,
    /// Drops refused here (uiinv_drops_refused).
    pub drops_refused: AtomicI64,
    /// Leading parts sent before a completed drop.
    pub drop_parts: AtomicI64,
    /// Click scopes opened (uiinv_scopes).
    pub scopes: AtomicI64,
    /// Calls recorded as rows (uiinv_recorded).
    pub recorded: AtomicI64,
    /// Scopes closed with a call that did not fit (uiinv_lost).
    pub lost: AtomicI64,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// DropInventory's guard entry, NO_INDEX none (arming).
    pub drop_index: Cell<u32>,
    /// The recorded exports' guard entries (zeros until the first arming, as C's).
    pub call_index: Cell<[u32; CALLS]>,
    /// Armed (arming).
    pub armed: Flag,
    /// A click's scope is open (the Lua half's scope calls).
    pub scope_open: Flag,
    /// A call of the open scope did not fit: the click is refused whole.
    pub record_lost: Flag,
    /// The open scope's rows, "name<tab>argument...<newline>", NUL-terminated.
    pub record: Cell<[c_char; RECORD_MAX]>,
    /// The rows' length in `record`.
    pub record_length: Cell<u32>,
    /// Why arming failed, "-" when armed; points at a literal or at `arm_why_text`.
    pub why: Cell<CText>,
    /// The text of an arming refusal "ui_inventory_<why>:<name>" (C's static in uiinv_arm_refuse).
    pub arm_why_text: Cell<[u8; ARM_WHY_BYTES]>,
    /// The status row's counters.
    pub counts: Counts,
}

/// A counter's start value.
#[allow(clippy::declare_interior_mutable_const)]
const ZERO: AtomicI64 = AtomicI64::new(0);

/// The one state.
pub static STATE: State = State {
    drop_index: Cell::new(NO_INDEX),
    call_index: Cell::new([0; CALLS]),
    armed: Flag::new(false),
    scope_open: Flag::new(false),
    record_lost: Flag::new(false),
    record: Cell::new([0; RECORD_MAX]),
    record_length: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    arm_why_text: Cell::new([0; ARM_WHY_BYTES]),
    counts: Counts {
        drops_captured: ZERO,
        drops_refused: ZERO,
        drop_parts: ZERO,
        scopes: ZERO,
        recorded: ZERO,
        lost: ZERO,
    },
};

/// InterlockedIncrement64 of a counter.
pub fn bump(counter: &AtomicI64) {
    counter.fetch_add(1, x4::Ordering::SeqCst);
}

/// A counter's value as C's plain read of a volatile LONG64.
pub fn count(counter: &AtomicI64) -> i64 {
    counter.load(x4::Ordering::Relaxed)
}

/// A counter set to 0 as C's plain store.
pub fn clear(counter: &AtomicI64) {
    counter.store(0, x4::Ordering::Relaxed);
}
