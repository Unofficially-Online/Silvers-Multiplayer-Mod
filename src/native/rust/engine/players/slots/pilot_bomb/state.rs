//! What pilot bomb keeps in Rust. The Move runs on X4's frame thread (others pass through), the capture in
//! pilot_stock's capture on the UI thread; counters Interlocked. The kept C part owns the arming state, the
//! vtable swap and X4's original Move.
use x4::{AtomicI64, Cell};

use super::c_api::{
    EnterTestFn, FindTestFn, LeaveTestFn, PLAYER_SLOTS, PortableTestFn, SlotTestFn, TargetTestFn,
};
use super::types::{CLASSES, NO_RAW_DISTANCE};

/// A counter per slot (index = slot number).
pub type SlotCounts = [AtomicI64; PLAYER_SLOTS + 1];

/// The module's counters (C's volatile LONG64 pbomb_* counts).
#[repr(C)]
pub struct Counts {
    /// Launcher Moves seen.
    pub moves: AtomicI64,
    /// Moves off the frame thread (X4's as they are).
    pub elsewhere: AtomicI64,
    /// Moves of a launcher no slot holds.
    pub other: AtomicI64,
    /// Moves outside the live window (bytes 0).
    pub idle: AtomicI64,
    /// Moves whose scope or player was refused (bytes 0).
    pub refused: AtomicI64,
    /// Moves per slot.
    pub slots: SlotCounts,
    /// Moves with the trigger per slot.
    pub shots: SlotCounts,
    /// Moves with the secondary trigger per slot.
    pub detonations: SlotCounts,
    /// Moves with the slot's pick in place per slot.
    pub picks: SlotCounts,
    /// Recorded picks whose component is gone.
    pub pick_lost: AtomicI64,
    /// Scope ends that failed.
    pub leave_fails: AtomicI64,
    /// Captures with a pick.
    pub captured: AtomicI64,
    /// Captures without a pick.
    pub capture_none: AtomicI64,
    /// Captures whose pick had no portable ID.
    pub capture_unportable: AtomicI64,
    /// Captures from the presented player [0] and X4's [1].
    pub capture_from: [AtomicI64; 2],
    /// Captures from the scripted soft target (tests).
    pub capture_script: AtomicI64,
    /// Moves per controller class.
    pub classes: [AtomicI64; CLASSES],
}

/// The tests' stand-ins and switches.
#[repr(C)]
pub struct Tests {
    /// The launcher's slot in place of the walk.
    pub slot: Cell<Option<SlotTestFn>>,
    /// The portable ID's lookup.
    pub find: Cell<Option<FindTestFn>>,
    /// Any thread is the frame thread.
    pub thread_any: Cell<i32>,
    /// The pilot window is live.
    pub live_any: Cell<i32>,
    /// The scope's entry.
    pub enter: Cell<Option<EnterTestFn>>,
    /// The scope's end.
    pub leave: Cell<Option<LeaveTestFn>>,
    /// The portable ID of a runtime ID.
    pub portable: Cell<Option<PortableTestFn>>,
    /// The soft target's object.
    pub target: Cell<Option<TargetTestFn>>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The counters.
    pub counts: Counts,
    /// gate.pilot_bomb_script: the soft target as this client's pick (tests only), written by the Lua method.
    pub script: Cell<i32>,
    /// The last capture's raw distances: [presented, X4's player][weapon pick, cursor pick].
    pub raw_distance: Cell<[[f32; 2]; 2]>,
    /// The last capture's raw picks had a component, as raw_distance.
    pub raw_component: Cell<[[u8; 2]; 2]>,
    /// The tick of the last Move for a slot.
    pub last_tick: Cell<u64>,
    /// The slot of the last Move for a slot.
    pub last_slot: Cell<u32>,
    /// The tests' stand-ins.
    pub tests: Tests,
}

/// The one state of the module.
pub static STATE: State = State {
    counts: Counts {
        moves: AtomicI64::new(0),
        elsewhere: AtomicI64::new(0),
        other: AtomicI64::new(0),
        idle: AtomicI64::new(0),
        refused: AtomicI64::new(0),
        slots: [const { AtomicI64::new(0) }; PLAYER_SLOTS + 1],
        shots: [const { AtomicI64::new(0) }; PLAYER_SLOTS + 1],
        detonations: [const { AtomicI64::new(0) }; PLAYER_SLOTS + 1],
        picks: [const { AtomicI64::new(0) }; PLAYER_SLOTS + 1],
        pick_lost: AtomicI64::new(0),
        leave_fails: AtomicI64::new(0),
        captured: AtomicI64::new(0),
        capture_none: AtomicI64::new(0),
        capture_unportable: AtomicI64::new(0),
        capture_from: [const { AtomicI64::new(0) }; 2],
        capture_script: AtomicI64::new(0),
        classes: [const { AtomicI64::new(0) }; CLASSES],
    },
    script: Cell::new(0),
    raw_distance: Cell::new([[NO_RAW_DISTANCE; 2]; 2]),
    raw_component: Cell::new([[0; 2]; 2]),
    last_tick: Cell::new(0),
    last_slot: Cell::new(0),
    tests: Tests {
        slot: Cell::new(None),
        find: Cell::new(None),
        thread_any: Cell::new(0),
        live_any: Cell::new(0),
        enter: Cell::new(None),
        leave: Cell::new(None),
        portable: Cell::new(None),
        target: Cell::new(None),
    },
};
