//! What the join keeps in Rust so far: PORD's switch and counts, the shape refresh and hold, the boot job hold. The
//! UI thread sets the switches and T (join/c_kept_lua.h); the admission and the step boundary (main thread) walk,
//! hold, forget and count; the status row reads them.
use x4::c::c_int;
use x4::{Address, Cell};

use super::c_api::{ThreadBlockFn, UpdateFn, update_native};
use super::orders_walk::CLASSES;

/// The physics scenes the hold walks (C's 3).
pub const SCENES: usize = 3;

/// The module's state (C's join_pord_* of session/join/join/path_orders.h and join_shape_* of shape_hold.h).
#[repr(C, align(16))]
pub struct State {
    /// native_gate_join_porders: the joiner drops the Path orders its load queued.
    pub on: Cell<c_int>,
    /// The joiner's queued orders at the admission's end (all ones: the list was unreadable).
    pub count: Cell<u64>,
    /// Orders destroyed by the drop.
    pub dropped: Cell<u64>,
    /// The joiner's commonest order classes: vtables as 9.00 RVAs (0 = none).
    pub classes: Cell<[u32; CLASSES]>,
    /// How many orders of each class.
    pub class_counts: Cell<[u32; CLASSES]>,
    /// native_gate_join_shape_refresh: the T whose boundary after T+1 forgets the shapes (0: none).
    pub shape_at: Cell<u64>,
    /// 1 on a joiner (its T comes from its package).
    pub shape_joiner: Cell<c_int>,
    /// Shape resets done.
    pub shape_resets: Cell<u32>,
    /// native_gate_join_shape_hold: every compound from the poses of T through T+1.
    pub shape_hold_on: Cell<c_int>,
    /// Holds done.
    pub shape_hold_calls: Cell<u64>,
    /// Bodies the joiner's holds refreshed.
    pub shape_hold_forced: Cell<u64>,
    /// Holders whose due time the holds pushed.
    pub shape_hold_held: Cell<u64>,
    /// X4's Body_UpdateShape (a test sets its own).
    pub shape_update: Cell<Option<UpdateFn>>,
    /// This thread's X4 block: a test's stand-in; None: join_tls_block (C's default value).
    pub shape_tls: Cell<Option<ThreadBlockFn>>,
    /// A test's physics scenes (NULL: the scene X4's global holds).
    pub shape_scene_test: Cell<[Address; SCENES]>,
    /// join_boot_job_hold: hold the job engine in the joiner's boot frames (off: holding all of Init made the first
    /// pass spawn objects apart).
    pub boot_job_hold: Cell<c_int>,
}

/// The one state.
pub static STATE: State = State {
    on: Cell::new(0),
    count: Cell::new(0),
    dropped: Cell::new(0),
    classes: Cell::new([0; CLASSES]),
    class_counts: Cell::new([0; CLASSES]),
    shape_at: Cell::new(0),
    shape_joiner: Cell::new(0),
    shape_resets: Cell::new(0),
    shape_hold_on: Cell::new(0),
    shape_hold_calls: Cell::new(0),
    shape_hold_forced: Cell::new(0),
    shape_hold_held: Cell::new(0),
    shape_update: Cell::new(Some(update_native)),
    shape_tls: Cell::new(None),
    shape_scene_test: Cell::new([Address::NULL; SCENES]),
    boot_job_hold: Cell::new(0),
};
