//! Shot modes, capacities, visual tuning and the C sample shared with display fixtures.
use x4::{Address, Cell};

/// Disabled, including unrecognised mode names.
pub const OFF: i32 = 0;
/// Show motion and compensate for the ships' displayed positions.
pub const LEAD: i32 = 1;
/// Show only interpolated motion.
pub const MOTION: i32 = 2;
/// Request one small display override on a render-only frame.
pub const PROBE: i32 = 3;
/// Capacity of the move callback's notes.
pub const NOTES: u32 = 8192;
/// Capacity of each sample generation and the frame's swap stack.
pub const ITEMS: u32 = 2048;
/// High bits used by the pointer hash.
pub const HASH_BITS: u32 = 13;
/// Power-of-two hash capacity.
pub const HASH: usize = 1 << HASH_BITS;
/// Longest sample interval that yields motion, in ticks.
pub const GAP: u64 = 4;
/// Lead decay time in seconds.
pub const TAU: f64 = 0.15;
/// Probe displacement in metres.
pub const PROBE_METRES: f64 = 5.0;
/// Inner distance for the visual correction in metres.
pub const BEND_NEAR: f64 = 100.0;
/// Outer distance for the visual correction in metres.
pub const BEND_FAR: f64 = 400.0;
/// Maximum display lead receiving the full correction.
pub const BEND_LEAD: f64 = 300.0;
/// Ignore larger display leads at this distance in metres.
pub const BEND_LEAD_MAX: f64 = 400.0;
/// Pilot slots checked by the display.
pub const PILOT_SLOTS: usize = 8;
/// Number of adjacent ships the ahead table can predict.
pub const AHEAD_SHIPS: usize = 256;
/// Maximum motion the display treats as continuous, in metres per step.
pub const SNAP_POSITION: f64 = 1000.0;
/// Maximum continuous rotation, in radians per step.
pub const SNAP_ANGLE: f64 = 0.5;
/// The adjacent zone reach in metres.
pub const FAR_METRES: f64 = 30000.0;
/// One translation or turn.
pub type Vector = [f64; 3];
/// One engine pose, including the fourth lane in every row.
pub type RawPose = [f32; 16];

/// The display's parent-frame transform.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Pose {
    /// Rows of the rotation.
    pub r: [f64; 9],
    /// Translation.
    pub t: Vector,
}

/// A display sample in the C double buffer, updated by the move worker.
#[repr(C)]
pub struct Item {
    /// Sampled object.
    pub object: Cell<Address>,
    /// Original engine block.
    pub block: Cell<Address>,
    /// Parent zone at sampling.
    pub zone: Cell<Address>,
    /// Runtime ID at sampling.
    pub id: Cell<u64>,
    /// Tick of this sample.
    pub tick: Cell<u64>,
    /// Tick of the first sample in this zone.
    pub first: Cell<u64>,
    /// Exact bytes used to reject a stale block.
    pub pose: Cell<RawPose>,
    /// Translation per step.
    pub dp: Cell<Vector>,
    /// Local turn per step.
    pub w: Cell<Vector>,
    /// One-based pilot slot of the source, zero if absent.
    pub own: Cell<u32>,
    /// Motion is usable.
    pub motion: Cell<u8>,
    /// Motion exceeded the continuous range.
    pub snap: Cell<u8>,
    /// Already searched the ahead table for an endpoint.
    pub aimed: Cell<u8>,
    /// The same runtime ID was found in the next sample.
    pub seen: Cell<u8>,
    /// Source ship's one-based place in the ahead table.
    pub from: Cell<u16>,
    /// Destination ship's one-based place in the ahead table.
    pub to: Cell<u16>,
    /// Source identity to validate the place.
    pub from_id: Cell<u64>,
    /// Destination identity to validate the place.
    pub to_id: Cell<u64>,
}
x4::cell_struct!(Item {
    object,
    block,
    zone,
    id,
    tick,
    first,
    pose,
    dp,
    w,
    own,
    motion,
    snap,
    aimed,
    seen,
    from,
    to,
    from_id,
    to_id,
});
