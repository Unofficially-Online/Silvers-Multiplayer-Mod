//! Everything the module keeps, in C's statics' types (tests read and set them by their C names).
//! All under view_lock: the note on X4's shot thread, the latch and the anchors on the frame thread, the arming,
//! the stop and the status row on the UI thread.
use x4::c::{c_int, c_uint};
use x4::{Address, CText, Cell};

use super::c_api::{FindFn, FrameFn};
use super::types::{MAX, Shot};

/// The module's state (C's vcam* statics).
#[repr(C, align(16))]
pub struct State {
    /// The noted shots (C's vcams).
    pub shots: Cell<[Shot; MAX]>,
    /// Armed by gate.view_cameras(1).
    pub armed: Cell<c_int>,
    /// The pins: 0 not checked yet, 1 they hold, -1 they do not.
    pub pins_checked: Cell<c_int>,
    /// Animated shots are noted too (gate.view_cameras_animated(1)).
    pub animated: Cell<c_int>,
    /// Notes at the animated site.
    pub animated_notes: Cell<u64>,
    /// Stand-ins in the shadow's camera list.
    pub shown: Cell<c_uint>,
    /// The shown stand-ins' anchor IDs.
    pub shown_ids: Cell<[u64; MAX]>,
    /// Shots noted.
    pub adds: Cell<u64>,
    /// Ends noted.
    pub ends: Cell<u64>,
    /// Shots dropped before their end.
    pub dropped: Cell<u64>,
    /// Shots of the client's own cutscenes (the manager's other list).
    pub local: Cell<u64>,
    /// Shots of cutscenes in neither list.
    pub other: Cell<u64>,
    /// Shots refused because every entry was in use.
    pub full: Cell<u64>,
    /// Notes without a readable shot.
    pub no_shot: Cell<u64>,
    /// Shots whose anchor was gone.
    pub gone: Cell<u64>,
    /// Attention chains recomputed.
    pub chains: Cell<u64>,
    /// Most stand-ins shown at once.
    pub peak: Cell<u64>,
    /// First latches anchored at the camera's anchor.
    pub at_camera: Cell<u64>,
    /// First latches anchored at the shot's target.
    pub at_target: Cell<u64>,
    /// Why the last arming was refused ("-": it was not).
    pub why: Cell<CText>,
    /// The image, or a test's stand-in region.
    pub base: Cell<Address>,
    /// X4's registry lookup (tests replace it).
    pub find: Cell<Option<FindFn>>,
    /// Tests: the shot in the frame at a site (read by the kept C walk).
    pub frame_override: Cell<Option<FrameFn>>,
}

/// The one instance.
pub static STATE: State = State {
    shots: Cell::new([Shot::FREE; MAX]),
    armed: Cell::new(0),
    pins_checked: Cell::new(0),
    animated: Cell::new(0),
    animated_notes: Cell::new(0),
    shown: Cell::new(0),
    shown_ids: Cell::new([0; MAX]),
    adds: Cell::new(0),
    ends: Cell::new(0),
    dropped: Cell::new(0),
    local: Cell::new(0),
    other: Cell::new(0),
    full: Cell::new(0),
    no_shot: Cell::new(0),
    gone: Cell::new(0),
    chains: Cell::new(0),
    peak: Cell::new(0),
    at_camera: Cell::new(0),
    at_target: Cell::new(0),
    why: Cell::new(CText::of(c"-")),
    base: Cell::new(Address::NULL),
    find: Cell::new(None),
    frame_override: Cell::new(None),
};
