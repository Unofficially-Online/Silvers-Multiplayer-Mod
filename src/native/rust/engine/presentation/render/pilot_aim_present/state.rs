//! What pilot aim present keeps. Arming on the UI thread; the table and the frame's counters on the frame thread
//! (the UI thread, inside slot 10); the sample on the UI thread (pilot_aim's capture). Tests fill the overrides.
use core::ffi::c_char;

use x4::{CText, Cell, Flag};

use super::c_api::{CollectOverride, Functions, GUNS, OwnOverride, ValueFn};
use super::types::{DOFS_SEEN_BYTES, Gun, Last, Sample};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// X4's muzzle, lead, dot place and GetTransformRelativeTo (filled at arming; tests fill their own).
    pub functions: Cell<Functions>,
    /// The own guns of this frame (frame thread).
    pub guns: Cell<[Gun; GUNS]>,
    /// Guns in the table (frame thread).
    pub gun_count: Cell<u32>,
    /// The value slot answers the table (frame thread, inside slot 10; C's volatile int).
    pub active: Flag,
    /// Armed (UI thread).
    pub armed: Flag,
    /// The value slot is ours (UI thread).
    pub installed: Flag,
    /// The pins: 0 not checked, 1 held, -1 failed (once per session).
    pub pins_checked: Cell<i32>,
    /// Why the last arming ended as it did.
    pub why: Cell<CText>,
    /// X4's value thunk (filled at arming; tests).
    pub value_original: Cell<ValueFn>,
    /// This client's latest aim.
    pub sample: Cell<Sample>,
    /// Frames whose cursor moved the sample's point.
    pub refreshed: Cell<u64>,
    /// Slot 10 calls past the arming guards.
    pub frames: Cell<u64>,
    /// Own guns met.
    pub guns_seen: Cell<u64>,
    /// Guns drawn at the aim.
    pub shown: Cell<u64>,
    /// Of those, locked.
    pub locks: Cell<u64>,
    /// Of those, at the aim's point.
    pub points: Cell<u64>,
    /// Guns at rest (as simulated).
    pub rest: Cell<u64>,
    /// Frames and icons without a fresh sample or space.
    pub stale: Cell<u64>,
    /// Guns whose joints could not be read.
    pub shape: Cell<u64>,
    /// Guns the solve did not solve.
    pub unsolved: Cell<u64>,
    /// Solves held at a limit.
    pub clamped: Cell<u64>,
    /// Value slot answers from the table.
    pub values: Cell<u64>,
    /// Lock icon answers.
    pub icons: Cell<u64>,
    /// Of those, locked.
    pub icon_locks: Cell<u64>,
    /// Samples noted.
    pub samples: Cell<u64>,
    /// The last solve's error, radians; -1 none.
    pub last_error: Cell<f32>,
    /// Dots moved onto the drawn gun.
    pub dots: Cell<u64>,
    /// Dots left where X4 put them (no time, or not finite).
    pub dots_refused: Cell<u64>,
    /// The dots' moved distances, summed.
    pub dot_sum: Cell<f64>,
    /// The largest moved distance.
    pub dot_max: Cell<f64>,
    /// The first own gun of the last frame drawn.
    pub last: Cell<Last>,
    /// The first own gun's joints as found: type:min:max,... ("-" until then).
    pub dofs_seen: Cell<[c_char; DOFS_SEEN_BYTES]>,
    /// Tests: this client's own slot.
    pub own_override: Cell<OwnOverride>,
    /// Tests: a gun's joints.
    pub collect_override: Cell<CollectOverride>,
    /// The gun the joint walk's callback fills (frame thread; C passes it in the walk's context).
    pub collecting: Cell<u32>,
    /// The joint walk met a joint it could not read (C's context's `bad`).
    pub collect_bad: Flag,
}

/// "-" and zeros: C's initial paimp_dofs_seen.
const fn dofs_unseen() -> [c_char; DOFS_SEEN_BYTES] {
    let mut text = [0; DOFS_SEEN_BYTES];
    text[0] = b'-' as c_char;
    text
}

/// The one state.
pub static STATE: State = State {
    functions: Cell::new(Functions::NONE),
    guns: Cell::new([Gun::ZEROED; GUNS]),
    gun_count: Cell::new(0),
    active: Flag::new(false),
    armed: Flag::new(false),
    installed: Flag::new(false),
    pins_checked: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    value_original: Cell::new(None),
    sample: Cell::new(Sample::ZEROED),
    refreshed: Cell::new(0),
    frames: Cell::new(0),
    guns_seen: Cell::new(0),
    shown: Cell::new(0),
    locks: Cell::new(0),
    points: Cell::new(0),
    rest: Cell::new(0),
    stale: Cell::new(0),
    shape: Cell::new(0),
    unsolved: Cell::new(0),
    clamped: Cell::new(0),
    values: Cell::new(0),
    icons: Cell::new(0),
    icon_locks: Cell::new(0),
    samples: Cell::new(0),
    last_error: Cell::new(-1.0),
    dots: Cell::new(0),
    dots_refused: Cell::new(0),
    dot_sum: Cell::new(0.0),
    dot_max: Cell::new(0.0),
    last: Cell::new(Last::ZEROED),
    dofs_seen: Cell::new(dofs_unseen()),
    own_override: Cell::new(None),
    collect_override: Cell::new(None),
    collecting: Cell::new(0),
    collect_bad: Flag::new(false),
};
