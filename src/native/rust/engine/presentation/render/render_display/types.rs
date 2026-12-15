//! The display's shared C records and the values used in pose arithmetic.
use x4::{Address, Cell};

/// Upper bound on a complete camera chain.
pub const CHAIN: usize = 24;
/// Position error histogram size, including the overflow bin.
pub const BUCKETS: usize = 8;
/// View bytes for the longest supported camera chain.
pub const BANK_BYTES: usize = CHAIN * super::x4_needs::ENTRY;
/// Four padded rows in the engine's single-precision representation.
pub type RawPose = [f32; 16];
/// A position, linear displacement or local rotation vector.
pub type Vector = [f64; 3];
/// Row-major linear transform.
pub type Matrix = [f64; 9];

/// Double-precision transform in a parent frame.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Pose {
    /// Rotation rows.
    pub r: Matrix,
    /// Translation in metres.
    pub t: Vector,
}

x4::plain_struct!(Pose { r, t });

/// Error distribution updated in the original C storage.
#[repr(C)]
pub struct Stat {
    /// Number of measurements.
    pub n: Cell<u64>,
    /// Sum in metres or radians.
    pub sum: Cell<f64>,
    /// Largest observation.
    pub max: Cell<f64>,
    /// Only position errors go into the histogram.
    pub bucket: Cell<[u64; BUCKETS]>,
}

x4::cell_struct!(Stat { n, sum, max, bucket });

/// The camera bank as we left it for one draw.
#[repr(C)]
pub struct Mark {
    /// Camera that must still be present at restore time.
    pub camera: Cell<Address>,
    /// First entry of the original vector.
    pub entries: Cell<Address>,
    /// Original anchor object.
    pub anchor: Cell<Address>,
    /// View bank index.
    pub bank: Cell<u32>,
    /// Number of recorded entries.
    pub count: Cell<u32>,
    /// Snapshot including all padding lanes.
    pub bytes: Cell<[u8; BANK_BYTES]>,
}
x4::cell_struct!(Mark { camera, entries, anchor, bank, count, bytes });

/// Slots include one for the local player, whose capture index may also be zero.
pub const SLOTS: u32 = 8;
/// Maximum populated sample count per generation.
pub const ITEMS: u32 = 4096;
/// Number of high bits in the object hash.
pub const HASH_BITS: u32 = 13;
/// Number of slots for linear probing.
pub const HASH: usize = 1 << HASH_BITS;
/// Large position changes in metres per step signal a placement.
pub const SNAP_POSITION: f64 = 1000.0;
/// Angular discontinuity threshold in radians.
pub const SNAP_ANGLE: f64 = 0.5;
/// A walking camera uses the smaller placement threshold.
pub const WALK_SNAP: f64 = 2.0;
/// Inclusion distance for an object in a neighbouring zone.
pub const FAR: f64 = 30000.0;
/// Maximum distance to a candidate zone's origin.
pub const FAR_ZONE: f64 = 300000.0;
/// Maximum number of retained zone transforms.
pub const FAR_ZONES: u32 = 256;
/// Sector enumeration limit.
pub const FAR_WALK: u64 = 8192;
/// Maximum children to walk under each chain member.
pub const NEAR_PER: u64 = 1024;

/// A camera sample shared with the render and prediction layers.
#[repr(C)]
pub struct Camera {
    /// Published after the camera, walk and prediction passes.
    pub valid: Cell<i32>,
    /// The sampled camera.
    pub camera: Cell<Address>,
    /// The bank header on that camera.
    pub table: Cell<Address>,
    /// The vector that supplied the chain.
    pub entries: Cell<Address>,
    /// Object at entry one.
    pub anchor: Cell<Address>,
    /// Entries in the occupied part of the vector.
    pub count: Cell<u64>,
    /// Unmodified bank at the step.
    pub bytes: Cell<[u8; BANK_BYTES]>,
    /// Each entry's pose block.
    pub chain_block: Cell<[Address; CHAIN]>,
    /// Each entry's parent at the step.
    pub chain_parent: Cell<[Address; CHAIN]>,
    /// Raw pose per block.
    pub chain_pose: Cell<[RawPose; CHAIN]>,
    /// One only for a complete chain read.
    pub chain_ok: Cell<[i32; CHAIN]>,
    /// Camera in the first object's frame.
    pub anchor_pose: Cell<Pose>,
}
x4::cell_struct!(Camera {
    valid,
    camera,
    table,
    entries,
    anchor,
    count,
    bytes,
    chain_block,
    chain_parent,
    chain_pose,
    chain_ok,
    anchor_pose
});

/// Inputs needed to walk one generation of the zone tree.
#[derive(Clone, Copy)]
pub struct Pass {
    /// Engine cache bank for this step.
    pub bank: u32,
    /// Destination generation of the sample table.
    pub next: u32,
}

/// A checked span of object pointers in the engine.
#[derive(Clone, Copy, Default)]
pub struct Children {
    /// Location of the first pointer.
    pub begin: Address,
    /// Count after checking the order and alignment of the two endpoints.
    pub count: u64,
}

/// The writable item shared with the ship and frame layers.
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

/// Anchor to each step's first presentation.
pub const GAP: i32 = 0;
/// Slew a constant-rate clock toward the step target.
pub const STEADY: i32 = 1;
/// Continue from measured presentation times.
pub const SMOOTH: i32 = 2;
/// Follow the gap clock unless the measured step rate falls behind.
pub const AUTO: i32 = 3;
/// Select the clock with less measured judder.
pub const BEST: i32 = 4;
/// Step frames use the first calibration slot.
pub const STEP: i32 = 0;
/// Render-only frames use the second calibration slot.
pub const RENDER: i32 = 1;
/// Midstep frames pair only with midstep presents.
pub const MID: i32 = 2;
/// One calibration per frame kind.
pub const KINDS: i32 = 3;
/// Pending presentation queue capacity.
pub const QUEUE: u32 = 16;
/// Index of the overflow bin for four steps or more.
pub const BINS: usize = 128;
/// Ignore presentation intervals longer than this many milliseconds.
pub const GAP_MS: i64 = 250;

/// One draw's eye sample. Its pose is completed after prediction, under the pacing lock.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct WalkEye {
    /// Whether this frame sampled the walking clock.
    pub has: i32,
    /// Which clock supplied the picture.
    pub pick: i32,
    /// Whether the camera pose was available.
    pub pose: i32,
    /// Whether the eye was moving.
    pub live: i32,
    /// Mouse motion along each axis.
    pub raw: [i32; 2],
    /// Simulation, ordinary render or midstep.
    pub kind: i32,
    /// Duration the midstep was held, in microseconds.
    pub shift_us: i32,
    /// Sequence of the walking pose.
    pub seq: u64,
    /// Clock time in steps.
    pub d: f64,
    /// Room position.
    pub t: Vector,
    /// Horizontal view angle.
    pub yaw: f64,
    /// Vertical view angle.
    pub pitch: f64,
    /// Tick of the room view sampled before prediction.
    pub sim_tick: u64,
    /// Accumulated mouse motion at the draw.
    pub look: [f64; 2],
    /// Heading of the sampled room view.
    pub sim_yaw: f64,
    /// Elevation of the sampled room view.
    pub sim_pitch: f64,
}

x4::plain_struct!(WalkEye {
    has,
    pick,
    pose,
    live,
    raw,
    kind,
    shift_us,
    seq,
    d,
    t,
    yaw,
    pitch,
    sim_tick,
    look,
    sim_yaw,
    sim_pitch
});

/// A frame recorded by the move worker and consumed on the main thread.
#[repr(C)]
pub struct Pending {
    /// Drawn time in steps.
    pub d: Cell<f64>,
    /// Estimated presentation in performance-counter units.
    pub est: Cell<i64>,
    /// Calibration slot.
    pub kind: Cell<i32>,
    /// This draw carries both clock samples.
    pub has_alt: Cell<i32>,
    /// Gap and steady times in simulation steps.
    pub alt: Cell<[f64; 2]>,
    /// Step issued at the draw, preserved until this frame is presented.
    pub tick: Cell<u64>,
    /// Clock and pose accompanying this frame.
    pub eye: Cell<WalkEye>,
}
x4::cell_struct!(Pending { d, est, kind, has_alt, alt, tick, eye });

/// A locked accumulator for the session or the current reporting window.
#[repr(C)]
pub struct Pace {
    /// Paired frame intervals.
    pub n: Cell<u64>,
    /// Intervals with under 0.05 step of progress.
    pub stalls: Cell<u64>,
    /// Drawn advances.
    pub hist_a: Cell<[u64; BINS + 1]>,
    /// Ratio of drawn to elapsed time.
    pub hist_r: Cell<[u64; BINS + 1]>,
    /// Total advance.
    pub sum_a: Cell<f64>,
    /// Sum of squared advances.
    pub sum_a2: Cell<f64>,
    /// Total presentation interval.
    pub sum_i: Cell<f64>,
    /// Sum of squared differences between advance and interval.
    pub sum_j2: Cell<f64>,
}
x4::cell_struct!(Pace { n, stalls, hist_a, hist_r, sum_a, sum_a2, sum_i, sum_j2 });

/// Interpolation presents one simulation step behind the clock.
pub const INTERPOLATE: i32 = 2;
/// Maximum explicit replacements in one display window.
pub const OVERRIDES: u32 = 4;
/// Number of retained display diagnostics.
pub const ROWS: u64 = 1024;

/// An explicitly supplied pose for one component.
#[repr(C)]
pub struct Override {
    /// Component to replace.
    pub object: Cell<Address>,
    /// Four compact rows without the padding lanes.
    pub pose: Cell<[f32; 12]>,
}
x4::cell_struct!(Override { object, pose });

/// A view cache slot temporarily pointing into the display's private pool.
#[repr(C)]
pub struct Swap {
    /// Location of the pointer.
    pub slot: Cell<Address>,
    /// Value to put back after rendering.
    pub engine: Cell<Address>,
    /// Value that must still be in place.
    pub mine: Cell<Address>,
}
x4::cell_struct!(Swap { slot, engine, mine });

/// One entry in the render diagnostics ring.
#[repr(C)]
pub struct Trace {
    /// Absolute row number.
    pub seq: Cell<u64>,
    /// Simulation tick.
    pub tick: Cell<u64>,
    /// Milliseconds since the Unix epoch.
    pub wall_ms: Cell<u64>,
    /// Offset in steps.
    pub s: Cell<f64>,
    /// Largest camera rotation.
    pub cam_rad: Cell<f64>,
    /// Largest camera displacement.
    pub cam_m: Cell<f64>,
    /// Largest item displacement.
    pub disp_m: Cell<f64>,
    /// Nonzero for a render-only frame.
    pub kind: Cell<u32>,
    /// Moving items considered.
    pub moved: Cell<u32>,
    /// Installed blocks including explicit overrides.
    pub swapped: Cell<u32>,
    /// Rejected stale items.
    pub stale: Cell<u32>,
    /// One when the camera bank was written.
    pub table: Cell<u32>,
}
x4::cell_struct!(Trace { seq, tick, wall_ms, s, cam_rad, cam_m, disp_m, kind, moved, swapped, stale, table });

/// Values accumulated by the frame before publishing a trace.
#[derive(Default)]
pub struct Frame {
    /// Moving or predicted items visited.
    pub moved: u32,
    /// Blocks installed for this draw.
    pub swapped: u32,
    /// Items whose step samples no longer matched.
    pub stale: u32,
    /// Whether the camera entries changed.
    pub table: u32,
    /// Selected presentation offset.
    pub offset: f64,
    /// Camera displacement for the trace.
    pub camera: Movement,
    /// Largest displayed translation.
    pub distance: f64,
}

/// Maximum camera displacements across the anchor and walking frames.
#[derive(Default)]
pub struct Movement {
    /// Orientation change.
    pub radians: f64,
    /// Translation.
    pub metres: f64,
}

/// Non-player cameras retained for restoration.
pub const OTHERS: u32 = 8;

/// No display displacement.
pub const OFF: i32 = 0;
/// Present the current clock offset without subtracting a step.
pub const EXTRAPOLATE: i32 = 1;
