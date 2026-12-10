//! What pilot transit keeps in Rust: the noted ship and the counters (Interlocked: the note comes on any of X4's
//! threads, the effect on the UI thread). The kept C part owns the arming state (ptran_on, ptran_asked,
//! ptran_installed, ptran_why), the page and X4's functions (ptran_fn).
use x4::AtomicI64;

/// The module's state (C's volatile LONG64 ptran_* words).
#[repr(C, align(16))]
pub struct State {
    /// The noted ship's runtime ID, 0 none.
    pub pending: AtomicI64,
    /// Passes of slot k's ship noted.
    pub notes: AtomicI64,
    /// Noted passes taken in a frame of the scope.
    pub passes: AtomicI64,
    /// Cockpit effects started.
    pub effects: AtomicI64,
    /// Passes with the camera in an external view (X4 gives none).
    pub external: AtomicI64,
    /// Passes whose player, ship or cockpit did not match.
    pub other: AtomicI64,
    /// Faults in X4's effect.
    pub faults: AtomicI64,
}

/// The one state of the module.
pub static STATE: State = State {
    pending: AtomicI64::new(0),
    notes: AtomicI64::new(0),
    passes: AtomicI64::new(0),
    effects: AtomicI64::new(0),
    external: AtomicI64::new(0),
    other: AtomicI64::new(0),
    faults: AtomicI64::new(0),
};

/// ptran_reset: the counters and the noted ship from 0 (the first arming).
pub fn reset() {
    for counter in [&STATE.notes, &STATE.passes, &STATE.effects, &STATE.external, &STATE.other, &STATE.faults]
    {
        counter.store(0, x4::Ordering::SeqCst);
    }
    STATE.pending.store(0, x4::Ordering::SeqCst);
    super::c_api::set_why_none();
}
