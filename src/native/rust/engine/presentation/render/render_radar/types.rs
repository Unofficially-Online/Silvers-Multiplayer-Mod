//! The camera model, rotation and pose types shared by the radar computations.
use x4::Address;

/// Disabled mode, also the result for an unrecognised name.
pub const OFF: i32 = 0;
/// Measure and apply the model.
pub const ROTATE: i32 = 1;
/// Measure the model without writing.
pub const OBSERVE: i32 = 2;
/// Rotate using the simulated pose instead of the refill pose.
pub const ROTATE_SIM: i32 = 3;
/// No matching model.
pub const NONE: i32 = 0;
/// The zone entry follows the ship's heading.
pub const YAW: i32 = 1;
/// The zone entry follows the whole ship rotation.
pub const FULL: i32 = 2;
/// The ship entry itself holds the radar.
pub const HUNG: i32 = 3;
/// Maximum rotation element error for a model match.
pub const TOLERANCE: f64 = 2e-3;
/// Largest correction in radians allowed in one draw.
pub const TURN_MAX: f64 = 0.5;
/// Number of banks that can be held in one call.
pub const CAMERAS: u32 = 2;
/// Number of ancestor vtables retained for status.
pub const CHAIN_SHOWN: u32 = 6;
/// Pilot slots searched in the prediction layer.
pub const PILOT_SLOTS: u32 = 8;
/// Three coordinates of a position.
pub type Vector = [f64; 3];
/// A row-major rotation.
pub type Matrix = [f64; 9];
/// The four float rows of a raw pose.
pub type RawPose = [f32; 16];

/// Parent-frame transform used by render_display.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Pose {
    /// Local axes in the parent frame.
    pub r: Matrix,
    /// Origin in the parent frame.
    pub t: Vector,
}

/// The radar camera whose controller and focus matched.
#[derive(Clone, Copy)]
pub struct Camera {
    /// Camera object.
    pub object: Address,
    /// Fixed-offset controller.
    pub controller: Address,
    /// The controller's map.
    pub map: Address,
    /// Runtime ID of the ship in focus.
    pub focus: u64,
}

/// The current bank's table and anchor.
#[derive(Clone, Copy)]
pub struct Table {
    /// Start of the entries in X4.
    pub entries: Address,
    /// Number of populated entries.
    pub count: u32,
    /// Key of the first non-camera entry.
    pub anchor: Address,
}

/// The two poses belonging to a displaced focus.
pub struct Displaced {
    /// The matching ship.
    pub object: Address,
    /// Its current drawn block.
    pub drawn: RawPose,
    /// The original simulated block.
    pub simulated: RawPose,
}

/// Maximum number of entries in a display camera's parent chain.
pub const CHAIN_MAX: usize = 24;
/// A local snapshot of a camera table, including the entry keys and padding.
pub type Bank = [u8; CHAIN_MAX * super::x4_needs::ENTRY];

/// The published universe camera list for this draw.
pub struct View {
    /// Published bank to read.
    pub bank: u32,
    /// Universe holding the camera list.
    pub universe: Address,
    /// Main camera to skip.
    pub player: Address,
    /// Number of cameras checked against the list capacity.
    pub count: usize,
}
