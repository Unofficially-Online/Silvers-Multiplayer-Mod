//! The C fixture and both render hooks operate on the same samples.
use x4::{Address, Cell};

/// Object slots per generation.
pub const ITEMS: u32 = 4096;
/// High hash bits used to select a slot.
pub const HASH_BITS: u32 = 13;
/// Power-of-two slots in each index.
pub const HASH: u32 = 1 << HASH_BITS;
/// Maximum entries in the sector vector.
pub const ZONES: usize = 4096;
/// Limit for each object below the camera zone.
pub const NEAR_PER: usize = 256;
/// Maximum moving objects followed per category.
pub const TRACK: u32 = 384;
/// Exclusive tracking range for far objects and shots in metres.
pub const FAR_M: f64 = 30000.0;
/// Farthest zone origin considered in metres.
pub const FAR_ZONE_M: f64 = 400000.0;
/// Largest measurable draw interval in milliseconds.
pub const GAP_MS: i64 = 250;
/// Maximum continuous translation per step in metres.
pub const SNAP_POSITION: f64 = 1000.0;
/// Maximum continuous rotation per step in radians.
pub const SNAP_ANGLE: f64 = 0.5;
/// Translation noise threshold in metres.
pub const MOVE_M: f64 = 0.001;
/// Rotation noise threshold in radians.
pub const MOVE_RAD: f64 = 0.0001;

/// Camera movement category.
pub const CAMT: u32 = 0;
/// Camera turn category.
pub const CAMR: u32 = 1;
/// Camera zone children.
pub const ZONE: u32 = 2;
/// Other zones and direct sector objects.
pub const FAR: u32 = 3;
/// Children below the camera zone.
pub const NEAR: u32 = 4;
/// Objects from the shot notes.
pub const SHOT: u32 = 5;

/// Four float rows with their padding lanes.
pub type Raw = [f32; 16];
/// Translation or rotation vector.
pub type Vector = [f64; 3];

/// Transform in the parent coordinate system.
#[derive(Clone, Copy, Default)]
#[repr(C)]
pub struct Pose {
    /// Rotation rows.
    pub r: [f64; 9],
    /// Translation in parent coordinates.
    pub t: Vector,
}

/// Camera history follows its zone only across consecutive samples.
#[repr(C)]
pub struct Camera {
    /// Camera sample is usable.
    pub valid: Cell<i32>,
    /// Translation exceeds the noise threshold.
    pub moving: Cell<i32>,
    /// Rotation exceeds the noise threshold.
    pub turning: Cell<i32>,
    /// Previous draw is usable.
    pub drawn_valid: Cell<i32>,
    /// Camera identity.
    pub camera: Cell<Address>,
    /// Containing zone.
    pub zone: Cell<Address>,
    /// Zone entry index.
    pub zi: Cell<u32>,
    /// Current simulation transform.
    pub sim: Cell<Pose>,
    /// Last step displacement.
    pub dp: Cell<Vector>,
    /// Step distance in metres.
    pub step_m: Cell<f64>,
    /// Step angle in radians.
    pub step_rad: Cell<f64>,
    /// Camera position in sector coordinates.
    pub sector: Cell<Vector>,
    /// Last drawn transform.
    pub drawn: Cell<Raw>,
    /// Last successful draw number.
    pub drawn_seq: Cell<u64>,
}

/// Cached step pose and last successful draw of one component.
#[repr(C)]
pub struct Object {
    /// Component identity.
    pub object: Cell<Address>,
    /// Parent in this view bank.
    pub parent: Cell<Address>,
    /// Runtime identity distinguishes reused addresses.
    pub id: Cell<u64>,
    /// Last successful draw number.
    pub drawn_seq: Cell<u64>,
    /// Step pose with padding.
    pub sim: Cell<Raw>,
    /// Last drawn pose with padding.
    pub drawn: Cell<Raw>,
    /// Last step displacement.
    pub dp: Cell<Vector>,
    /// Step distance in metres.
    pub step_m: Cell<f64>,
    /// Step angle in radians.
    pub step_rad: Cell<f64>,
    /// Distance from camera in sector coordinates.
    pub dist: Cell<f64>,
    /// Histogram category.
    pub cat: Cell<u8>,
    /// Translation qualifies for tracking.
    pub moving: Cell<u8>,
    /// Rotation qualifies for tracking.
    pub turning: Cell<u8>,
    /// Selected for draw measurements.
    pub tracked: Cell<u8>,
    /// Previous draw is usable.
    pub drawn_valid: Cell<u8>,
}
