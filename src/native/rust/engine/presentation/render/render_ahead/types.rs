//! Poses, display samples and the table shared with render_shots.
use x4::{Address, Cell};

/// Ships that can be drawn ahead together.
pub const SHIPS: usize = 256;
/// Number of HUD pose replacements in one scope.
pub const HUD: usize = 64;
/// Recent deaths retained for matching new objects.
pub const GRAVES: usize = 16;
/// Distinct kinds of object seen where ships died.
pub const KINDS: usize = 12;
/// Full horizon up to this distance, in metres.
pub const NEAR: f64 = 10000.0;
/// Zero horizon from this distance on, in metres.
pub const FAR: f64 = 12000.0;
/// Maximum extrapolated distance in metres.
pub const LEAD: f64 = 250.0;
/// Time constant of the correction, in seconds.
pub const TAU: f64 = 0.1;
/// Discard a correction this large in metres.
pub const SNAP: f64 = 60.0;
/// Discard a turn correction this large in radians.
pub const SNAP_ANGLE: f64 = 0.6;
/// Steps from fully off to fully on.
pub const RAMP: f64 = 30.0;
/// Minimum displacement per step in metres for a new ship.
pub const REST: f64 = 0.02;
/// Translation or rotation vector.
pub type Vector = [f64; 3];
/// Three rows of local axes.
pub type Matrix = [f64; 9];

/// Transform from a ship to its parent (rdisp_xf).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Pose {
    /// The local axes expressed in the parent.
    pub r: Matrix,
    /// The local origin in the parent.
    pub t: Vector,
}

/// One sample in render_display's current generation (rdisp_item).
#[repr(C)]
pub struct Item {
    /// The sampled component.
    pub object: Cell<Address>,
    /// X4's view block at sampling.
    pub block: Cell<Address>,
    /// The sampled parent.
    pub parent: Cell<Address>,
    /// The component's runtime ID.
    pub id: Cell<u64>,
    /// The first four rows of the view block.
    pub pose: Cell<[f32; 16]>,
    /// Motion over the last step, in the parent's axes.
    pub dp: Cell<Vector>,
    /// Turn over the last step, in the local axes.
    pub w: Cell<Vector>,
    /// The display sample carries motion.
    pub motion: Cell<u8>,
    /// This sample moved since the last step.
    pub moved: Cell<u8>,
    /// The display discarded a discontinuity.
    pub snap: Cell<u8>,
    /// The vtable check already excluded this object.
    pub other: Cell<u8>,
    /// Absent from the previous generation.
    pub fresh: Cell<u8>,
    /// One-based place in the ship table, zero for an ordinary sample.
    pub ahead: Cell<u16>,
}
x4::cell_struct!(Item { object, block, parent, id, pose, dp, w, motion, moved, snap, other, fresh, ahead });

/// One C-owned ship, written by the move worker and also read by the frame and the UI.
#[repr(C)]
pub struct Ship {
    /// Runtime ID, zero for a free place.
    pub id: Cell<u64>,
    /// Issued tick of this prediction.
    pub tick: Cell<u64>,
    /// Live component at sampling.
    pub object: Cell<Address>,
    /// Reference frame of the prediction.
    pub parent: Cell<Address>,
    /// Effective lead in steps.
    pub h: Cell<f64>,
    /// Extrapolated pose before smoothing.
    pub g: Cell<Pose>,
    /// A step of motion at the predicted pose.
    pub dp: Cell<Vector>,
    /// Local turn per step.
    pub w: Cell<Vector>,
    /// Translation correction still to decay.
    pub cp: Cell<Vector>,
    /// Rotation correction still to decay.
    pub cr: Cell<Vector>,
    /// Simulated translation.
    pub at: Cell<Vector>,
    /// Simulated motion in the parent frame.
    pub step: Cell<Vector>,
    /// The same motion in local axes, carried across parent changes.
    pub body: Cell<Vector>,
}
x4::cell_struct!(Ship { id, tick, object, parent, h, g, dp, w, cp, cr, at, step, body });
