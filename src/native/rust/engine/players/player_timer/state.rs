//! What the player timer keeps. Arming, check and restore on the UI thread; the calls and failures
//! Interlocked; the counters, the deadline bits and the object table belong to the UI thread's admitted
//! Moves.
use x4::{Address, AtomicI64, CText, Cell, Flag};

use super::types::{
    HazardFn, MoveFn, OBJECTS, SlotAgentFn, SlotDriveFn, SlotEnterFn, SlotLeaveFn, SlotParkedFn,
};

/// The counters of the admitted Moves.
pub struct Counts {
    /// Moves in an admitted frame with a readable time and deadline.
    pub admitted: Cell<u64>,
    /// First deadlines set (one per new object).
    pub rebased: Cell<u64>,
    /// The tick of the first one.
    pub first: Cell<u64>,
    /// Moves after which the deadline changed (X4 rebuilt and re-armed it).
    pub fires: Cell<u64>,
    /// The tick of the last one.
    pub last_fire: Cell<u64>,
    /// Admitted-frame Moves whose thread time or deadline was unreadable (run unchanged).
    pub unreadable: Cell<u64>,
    /// New objects past the table's room.
    pub full: Cell<u64>,
}

/// The deadline's bits as last seen (the doubles' bit patterns, as C's memcpy into uint64_t).
pub struct Deadlines {
    /// The first deadline X4 drew, before ours.
    pub before: Cell<u64>,
    /// Ours.
    pub after: Cell<u64>,
    /// The autopilot failure deadline at that call (0 when unreadable).
    pub autopilot: Cell<u64>,
    /// The deadline X4 set at the last fire.
    pub next: Cell<u64>,
}

/// The hooks other modules set at their arming (UI thread) and every Move reads.
pub struct Hooks {
    /// pilot_foot_body: slot k's scope opened around its player's Move.
    pub slot_enter: Cell<Option<SlotEnterFn>>,
    /// pilot_foot_body: slot k's scope closed.
    pub slot_leave: Cell<Option<SlotLeaveFn>>,
    /// pilot_foot_body: the slots' players X4 does not reach this frame.
    pub slot_parked: Cell<Option<SlotParkedFn>>,
    /// pilot_foot_body: X4's per-object driver before such a Move.
    pub slot_drive: Cell<Option<SlotDriveFn>>,
    /// pilot_foot_agent: slot k's crowd agent.
    pub slot_agent: Cell<Option<SlotAgentFn>>,
    /// hazard_check: before every player's Move.
    pub hazard_before: Cell<Option<HazardFn>>,
    /// hazard_check: after it.
    pub hazard_after: Cell<Option<HazardFn>>,
}

x4::hub! {
    /// Every Move through the wrapper: Interlocked (a hub: step_trace has a field of the same name, so the C
    /// name cannot be a macro).
    pub static CALLS: AtomicI64 = AtomicI64::new(0) => "pt_calls";
}

/// The module's state (C's file-scope variables).
#[repr(C, align(16))]
pub struct State {
    /// The entry holds our wrapper.
    pub installed: Flag,
    /// The entry was given back at the stop.
    pub restored: Flag,
    /// Failed checks (each stops the gate with STOP_REASON): Interlocked.
    pub failures: AtomicI64,
    /// The counters.
    pub counts: Counts,
    /// The deadline's bits.
    pub deadlines: Deadlines,
    /// The player objects seen in admitted Moves, in order of their first one.
    pub objects: Cell<[Address; OBJECTS]>,
    /// How many of them.
    pub object_count: Cell<u32>,
    /// Tests only: the Move instead of U::Player::vfunc674.
    pub original_override: Cell<Option<MoveFn>>,
    /// Where arming or the last failure stopped (a static text).
    pub stage: Cell<CText>,
    /// The other modules' hooks.
    pub hooks: Hooks,
}

/// The module's state.
pub static STATE: State = State {
    installed: Flag::new(false),
    restored: Flag::new(false),
    failures: AtomicI64::new(0),
    counts: Counts {
        admitted: Cell::new(0),
        rebased: Cell::new(0),
        first: Cell::new(0),
        fires: Cell::new(0),
        last_fire: Cell::new(0),
        unreadable: Cell::new(0),
        full: Cell::new(0),
    },
    deadlines: Deadlines {
        before: Cell::new(0),
        after: Cell::new(0),
        autopilot: Cell::new(0),
        next: Cell::new(0),
    },
    objects: Cell::new([Address::NULL; OBJECTS]),
    object_count: Cell::new(0),
    original_override: Cell::new(None),
    stage: Cell::new(CText::of(c"idle")),
    hooks: Hooks {
        slot_enter: Cell::new(None),
        slot_leave: Cell::new(None),
        slot_parked: Cell::new(None),
        slot_drive: Cell::new(None),
        slot_agent: Cell::new(None),
        hazard_before: Cell::new(None),
        hazard_after: Cell::new(None),
    },
};

/// Set the stage text (C: pt_stage = "...").
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.stage.set(CText::of(text));
}
