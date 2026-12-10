//! What player navigation upkeep keeps. Arming and restore on the UI thread; the calls and failures Interlocked;
//! the frame's counters and the last row are the main thread's (the controller's update runs there).
use x4::{AtomicI64, CText, Cell, Flag};

use super::c_api::{AssistFn, UpkeepFn};
use super::types::{ShipState, TICK_NONE};

/// The counters of admitted frames (main thread).
pub struct Counts {
    /// Calls in admitted frames.
    pub admitted: Cell<u64>,
    /// Calls on the manual branch.
    pub manual: Cell<u64>,
    /// Agent-branch calls without the autopilot flag.
    pub parked: Cell<u64>,
    /// Agent-branch calls inside actor_all's ship scope.
    pub scoped: Cell<u64>,
    /// Agent-branch calls outside it.
    pub unscoped: Cell<u64>,
    /// Agent-branch calls that drew from the thread's word.
    pub drawn: Cell<u64>,
    /// Rows pushed to nav_cadence.
    pub rows: Cell<u64>,
    /// Rows skipped for a ship without a portable key.
    pub unmapped: Cell<u64>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The entry holds our hook.
    pub installed: Flag,
    /// The entry was given back at the stop.
    pub restored: Flag,
    /// A row was pushed (the last one is valid).
    pub seen: Flag,
    /// Every call through the hook: Interlocked.
    pub calls: AtomicI64,
    /// Failures (each stops the gate with reason 95): Interlocked.
    pub failures: AtomicI64,
    /// The counters.
    pub counts: Counts,
    /// Tests only: the assist query instead of the controller's vfunc49.
    pub assist_override: Cell<Option<AssistFn>>,
    /// The frame the frame counter belongs to.
    pub tick: Cell<u64>,
    /// Calls in this frame.
    pub frame_admitted: Cell<u64>,
    /// The last row pushed.
    pub last: Cell<ShipState>,
    /// Tests only: the update instead of PlayerController::vfunc33 (read by the kept C hook).
    pub original_override: Cell<Option<UpkeepFn>>,
    /// Where arming or the last failure stopped (a static text).
    pub stage: Cell<CText>,
}

/// The module's state.
pub static STATE: State = State {
    installed: Flag::new(false),
    restored: Flag::new(false),
    seen: Flag::new(false),
    calls: AtomicI64::new(0),
    failures: AtomicI64::new(0),
    counts: Counts {
        admitted: Cell::new(0),
        manual: Cell::new(0),
        parked: Cell::new(0),
        scoped: Cell::new(0),
        unscoped: Cell::new(0),
        drawn: Cell::new(0),
        rows: Cell::new(0),
        unmapped: Cell::new(0),
    },
    assist_override: Cell::new(None),
    tick: Cell::new(TICK_NONE),
    frame_admitted: Cell::new(0),
    last: Cell::new(ShipState::ZERO),
    original_override: Cell::new(None),
    stage: Cell::new(CText::of(c"idle")),
};

/// Set the stage text (C: nav_player_stage = "...").
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.stage.set(CText::of(text));
}
