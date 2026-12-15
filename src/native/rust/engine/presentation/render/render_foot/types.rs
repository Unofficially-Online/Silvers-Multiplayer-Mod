//! Shared samples and diagnostics in their C layouts, plus display policy.
use x4::{Address, Cell};

/// No display layer.
pub const OFF: i32 = 0;
/// Interpolate the figure's own motion.
pub const MOVE: i32 = 1;
/// Record only.
pub const OBSERVE: i32 = 2;
/// Place the figure behind its player.
pub const FOLLOW: i32 = 3;
/// Alternate the three behaviours for the diagnostic probe.
pub const CYCLE: i32 = 4;
/// Follow the player's horizontal and vertical position, including a moving lift.
pub const CARRY: i32 = 5;
/// Standing eye height above the deck in metres.
pub const EYE: f64 = 1.65;
/// Steps per mode during the cycle.
pub const CYCLE_TICKS: u64 = 150;
/// Highest player slot, with zero reserved.
pub const SLOTS: u32 = 8;
/// Maximum change in position per step, in metres.
pub const SNAP_M: f64 = 2.0;
/// Maximum turn per step, in radians.
pub const SNAP_ANGLE: f64 = 0.5;
/// Distance behind the player in metres.
pub const BACK: f64 = 0.5;
/// Ground speed below which to update the floor height, in metres per second.
pub const FLOOR_SPEED: f64 = 1.0;
/// Largest accepted jump in metres.
pub const LIFT_MAX: f64 = 1.0;
/// Entries in the diagnostic ring.
pub const ROWS: u64 = 16384;
/// Named slots recorded per frame.
pub const PEOPLE: usize = 3;
/// Complete animation samples per figure.
pub const ANIMS: usize = 4;
/// Maximum room ancestry.
pub const CHAIN: usize = 12;
/// Maximum camera ancestry.
pub const CHAIN_MAX: usize = 24;
/// Four float rows including their padding lanes.
pub type RawPose = [f32; 16];
/// Translation or angular motion.
pub type Vector = [f64; 3];
/// Position in the diagnostic trace.
pub type Point = [f32; 3];
/// Temporary copy of the view table.
pub type Bank = [u8; CHAIN_MAX * super::x4_needs::ENTRY];

/// Display transform composed in the parent frame.
#[derive(Clone, Copy, Default)]
#[repr(C)]
pub struct Pose {
    /// Rotation matrix.
    pub r: [f64; 9],
    /// Position.
    pub t: Vector,
}

/// One figure's last step in the C sample table.
#[repr(C)]
pub struct Item {
    /// Verified live figure.
    pub object: Cell<Address>,
    /// Published block at the step.
    pub block: Cell<Address>,
    /// Cached parent.
    pub parent: Cell<Address>,
    /// Named runtime ID.
    pub id: Cell<u64>,
    /// Tick of this sample.
    pub tick: Cell<u64>,
    /// All bytes of the step pose.
    pub pose: Cell<RawPose>,
    /// Linear motion over the last step.
    pub dp: Cell<Vector>,
    /// Local turn over the last step.
    pub w: Cell<Vector>,
    /// Nonzero for a verified figure.
    pub valid: Cell<u8>,
    /// A usable velocity was measured.
    pub motion: Cell<u8>,
    /// The measured motion was discontinuous.
    pub snap: Cell<u8>,
    /// The player's position in the figure's room is known.
    pub place_ok: Cell<u8>,
    /// Two consecutive positions provided a usable step.
    pub place_motion: Cell<u8>,
    /// The player's original room.
    pub place_room: Cell<Address>,
    /// Horizontal x and z, followed by heading.
    pub place: Cell<Vector>,
    /// Change in horizontal position and wrapped heading.
    pub place_d: Cell<Vector>,
    /// Player eye height in the figure's room.
    pub place_y: Cell<f64>,
    /// Change of eye height since the previous sample.
    pub place_dy: Cell<f64>,
    /// Ground, air or unknown.
    pub ground: Cell<i8>,
    /// Height above the player's floor.
    pub lift: Cell<f64>,
    /// Change in height since the preceding step.
    pub lift_d: Cell<f64>,
}
x4::cell_struct!(Item {
    object,
    block,
    parent,
    id,
    tick,
    pose,
    dp,
    w,
    valid,
    motion,
    snap,
    place_ok,
    place_motion,
    place_room,
    place,
    place_d,
    place_y,
    place_dy,
    ground,
    lift,
    lift_d,
});

/// Part of the in-flight trace visible to the reader.
#[repr(C)]
pub struct Person {
    /// Low 24 bits of the figure's ID.
    pub id: Cell<u32>,
    /// Local pose present.
    pub ok: Cell<u8>,
    /// Zero for untouched, one for moving and two for following.
    pub drawn: Cell<u8>,
    /// Player pose present.
    pub player_ok: Cell<u8>,
    /// Number of complete animation samples.
    pub anims: Cell<u8>,
    /// Matching animation index or 255.
    pub current: Cell<u8>,
    /// Ground state or -1.
    pub ground: Cell<i8>,
    /// Room-local position.
    pub local: Cell<Point>,
    /// Room-local heading.
    pub yaw: Cell<f32>,
    /// Position in the camera zone.
    pub zone: Cell<Point>,
    /// Player location in the player's room.
    pub player: Cell<Point>,
    /// Player heading.
    pub player_yaw: Cell<f32>,
    /// Animation times.
    pub elapsed: Cell<[f32; ANIMS]>,
    /// Height shown this frame.
    pub lift: Cell<f32>,
    /// Short motion data identifiers.
    pub motion: Cell<[u16; ANIMS]>,
}
x4::cell_struct!(Person {
    id,
    ok,
    drawn,
    player_ok,
    anims,
    current,
    ground,
    local,
    yaw,
    zone,
    player,
    player_yaw,
    elapsed,
    lift,
    motion,
});

/// A shared ring entry, updated field by field after reserving its sequence.
#[repr(C)]
pub struct Trace {
    /// Reserved sequence number.
    pub seq: Cell<u64>,
    /// Simulation tick.
    pub tick: Cell<u64>,
    /// Elapsed microseconds at capture.
    pub us: Cell<i64>,
    /// Elapsed microseconds at presentation.
    pub present_us: Cell<i64>,
    /// World time offset in steps.
    pub s_world: Cell<f32>,
    /// Camera time offset in steps.
    pub s_camera: Cell<f32>,
    /// Step, render-only or midstep.
    pub kind: Cell<u8>,
    /// Finite view of the zone.
    pub cam_ok: Cell<u8>,
    /// Walking camera in use.
    pub walking: Cell<u8>,
    /// Named slots in this row.
    pub people: Cell<u8>,
    /// Effective display mode.
    pub mode: Cell<u8>,
    /// Camera position.
    pub cam: Cell<Point>,
    /// Camera forward axis.
    pub fwd: Cell<Point>,
    /// The named figures in slot order.
    pub p: [Person; PEOPLE],
    /// One-based pilot slot per figure.
    pub slot: Cell<[u8; PEOPLE]>,
}
x4::cell_struct!(Trace {
    seq,
    tick,
    us,
    present_us,
    s_world,
    s_camera,
    kind,
    cam_ok,
    walking,
    people,
    mode,
    cam,
    fwd,
    p,
    slot,
});
