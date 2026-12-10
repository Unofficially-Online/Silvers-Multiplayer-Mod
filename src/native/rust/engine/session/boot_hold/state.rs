//! What the boot hold keeps (C's boot_hold_* statics). The arm and the hold run on the UI thread, the admission
//! and the check on the main thread; `active` and `failures` are Interlocked words.
use x4::{AtomicI32, AtomicI64, CText, Cell};

use super::types::UNREAD;

/// The boot hold's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 from the arm to the restore: the hold may skip Move (boot_hold_active; Interlocked).
    pub active: AtomicI32,
    /// 1 once the arm installed the patch (boot_hold_armed).
    pub armed: Cell<i32>,
    /// 1 while X4's call goes to our thunk slot (boot_hold_installed).
    pub installed: Cell<i32>,
    /// 1 once the stop put X4's call back (boot_hold_restored).
    pub restored: Cell<i32>,
    /// 1 once the first gated step was admitted with a held call (boot_hold_admitted).
    pub admitted: Cell<i32>,
    /// The call's aligned word as X4 has it (boot_hold_original_word).
    pub original_word: Cell<u64>,
    /// The call's word aimed at our thunk slot (boot_hold_patched_word).
    pub patched_word: Cell<u64>,
    /// Move calls skipped during the boot (boot_hold_held).
    pub held: Cell<u64>,
    /// Move calls that came through the hook (boot_hold_moves).
    pub moves: Cell<u64>,
    /// The tick whose Move ran what was held (boot_hold_released; 0 not yet).
    pub released: Cell<u64>,
    /// Queued wakes at the last held call (boot_hold_pending; UNREAD when unreadable).
    pub pending: Cell<u64>,
    /// Queued wakes at the admission (boot_hold_admit_pending).
    pub admit_pending: Cell<u64>,
    /// Queued wakes when the held work was released (boot_hold_release_pending).
    pub release_pending: Cell<u64>,
    /// Updates that ran where they must not (boot_hold_failures; Interlocked).
    pub failures: AtomicI64,
    /// Where the hold stands, for the status row (boot_hold_stage).
    pub stage: Cell<CText>,
}

/// The one instance.
pub static STATE: State = State {
    active: AtomicI32::new(0),
    armed: Cell::new(0),
    installed: Cell::new(0),
    restored: Cell::new(0),
    admitted: Cell::new(0),
    original_word: Cell::new(0),
    patched_word: Cell::new(0),
    held: Cell::new(0),
    moves: Cell::new(0),
    released: Cell::new(0),
    pending: Cell::new(UNREAD),
    admit_pending: Cell::new(UNREAD),
    release_pending: Cell::new(UNREAD),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
};
