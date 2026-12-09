//! What the HUD zone keeps. Switches and the rescan entry set by the Lua arming on the UI thread; the scope pass's
//! results on the UI thread; counters interlocked. The event handlers' state stays C's (c_shared.h).
use x4::{Address, AtomicI64, Cell, Flag};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Armed on a client of slot 2..N and asked (the Lua arming writes it; a fault in X4's rescan clears it).
    pub on: Flag,
    /// What gate.pilot_present_hud_zone was last asked (the Lua arming).
    pub asked: Flag,
    /// The scanners' slot 570: image+PHZ_SCAN, or a test's (phz_pins; tests).
    pub scan: Cell<Address>,
    /// Scanners found in the last pass that got to the walk's end (UI thread).
    pub last_scanners: Cell<u32>,
    /// Runtime ID of the zone the last rescanned scanner held (UI thread).
    pub last_from: Cell<u64>,
    /// Runtime ID of the zone the last rescan anchored to (UI thread).
    pub last_to: Cell<u64>,
    /// Scope passes past the guards (interlocked).
    pub passes: AtomicI64,
    /// Rescans run (interlocked).
    pub rescans: AtomicI64,
    /// Faults in X4's code in a pass: each ends the module on this client (interlocked).
    pub faults: AtomicI64,
    /// Passes whose manager player was not X4's own (interlocked).
    pub other: AtomicI64,
    /// Passes whose player had no zone (interlocked).
    pub nozone: AtomicI64,
    /// Passes ended by an unreadable manager, map or node (interlocked).
    pub unreadable: AtomicI64,
}

/// The one state.
pub static STATE: State = State {
    on: Flag::new(false),
    asked: Flag::new(false),
    scan: Cell::new(Address::NULL),
    last_scanners: Cell::new(0),
    last_from: Cell::new(0),
    last_to: Cell::new(0),
    passes: AtomicI64::new(0),
    rescans: AtomicI64::new(0),
    faults: AtomicI64::new(0),
    other: AtomicI64::new(0),
    nozone: AtomicI64::new(0),
    unreadable: AtomicI64::new(0),
};
