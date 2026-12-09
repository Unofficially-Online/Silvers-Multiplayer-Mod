//! Pilot aim present's records (types.h keeps their C twins; c_api.rs mirrors them) and the solve's constants.
use x4::Address;

/// Joints of one gun the solve moves at most (PAIMP_JOINTS).
pub const JOINTS: usize = 4;
/// A sample older than this many ticks is not shown (PAIMP_SAMPLE_AGE).
pub const SAMPLE_AGE_TICKS: u64 = 2;
/// Gauss-Newton iterations (PAIMP_ITERATIONS).
pub const ITERATIONS: u32 = 6;
/// The Jacobian's difference, radians (PAIMP_STEP).
pub const STEP: f32 = 1e-3;
/// The normal equations' damping (PAIMP_DAMPING).
pub const DAMPING: f32 = 1e-6;
/// The barrel's angle off the aim when solved, radians, when not clamped (PAIMP_CONVERGED).
pub const CONVERGED: f32 = 1e-4;
/// X4's ray through the cursor is this long (PAIMP_RAY).
pub const RAY: f32 = 100000.0;
/// The first gun's joints as found, text bytes (paimp_dofs_seen).
pub const DOFS_SEEN_BYTES: usize = 160;
/// A joint with no usable limits turns all the way round: -pi..pi (C's 3.14159265f is this float).
pub const HALF_TURN: f32 = core::f32::consts::PI;
/// The pinned functions (paimp_pins_list).
pub const PINS: usize = 6;
/// Joints a chain holds at most before the shape is refused (C's `> 64u`).
pub const CHAIN_JOINTS_MAX: usize = 64;
/// DOF entries a joint holds at most before the shape is refused (C's `> 6u`).
pub const JOINT_DOFS_MAX: usize = 6;
/// The first DOF type that is a rotation (types 4..6 turn; 1..3 move).
pub const ROTATION_FIRST: i32 = 4;
/// The last DOF type that is a rotation.
pub const ROTATION_LAST: i32 = 6;

/// One joint of a gun (C's paimp_joint).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Joint {
    /// The joint in X4's memory (its IKValue at +0x678).
    pub at: Address,
    /// The value the slot answers while the table is up.
    pub value: f32,
    /// The simulation's value (the joint's +0x08).
    pub sim: f32,
    /// The lower limit.
    pub lo: f32,
    /// The upper limit.
    pub hi: f32,
    /// The DOF type 1..6.
    pub r#type: i32,
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(Joint { at, value, sim, lo, hi, r#type, pad });

impl Joint {
    /// All zero (C's memset).
    pub const ZEROED: Joint =
        Joint { at: Address::NULL, value: 0.0, sim: 0.0, lo: 0.0, hi: 0.0, r#type: 0, pad: [0; 4] };

    /// A rotation joint: the solve moves only these (paimp_rotation).
    pub fn rotates(&self) -> bool {
        self.r#type >= ROTATION_FIRST && self.r#type <= ROTATION_LAST
    }
}

/// One own gun in the table (C's paimp_gun).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Gun {
    /// The gun in X4's memory.
    pub gun: Address,
    /// Joints found (0: the table does not answer for it).
    pub count: u32,
    /// Drawn at the aim this frame.
    pub shown: i32,
    /// Locked by X4's lock rule this frame.
    pub locked: i32,
    /// C's padding before the joints.
    pub pad: [u8; 4],
    /// The joints.
    pub j: [Joint; JOINTS],
}
x4::plain_struct!(Gun { gun, count, shown, locked, pad, j });

impl Gun {
    /// All zero (C's memset).
    pub const ZEROED: Gun =
        Gun { gun: Address::NULL, count: 0, shown: 0, locked: 0, pad: [0; 4], j: [Joint::ZEROED; JOINTS] };
}

/// This client's latest aim (C's paimp_sample: point as sampled, now as the cursor is in this frame, ray: the
/// cursor's ray when the sample was taken).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Sample {
    /// The tick it was captured for.
    pub tick: u64,
    /// The aim as sampled (the ship's frame).
    pub point: [f32; 3],
    /// The aim turned by the cursor in this frame.
    pub now: [f32; 3],
    /// The cursor's ray at the sample.
    pub ray: [f32; 3],
    /// The steer bits (PAIM_STEER_*).
    pub steer: u8,
    /// C's padding.
    pub pad: [u8; 3],
    /// A sample was taken.
    pub valid: i32,
    /// `ray` was read.
    pub ray_ok: i32,
}
x4::plain_struct!(Sample { tick, point, now, ray, steer, pad, valid, ray_ok });

impl Sample {
    /// All zero.
    pub const ZEROED: Sample = Sample {
        tick: 0,
        point: [0.0; 3],
        now: [0.0; 3],
        ray: [0.0; 3],
        steer: 0,
        pad: [0; 3],
        valid: 0,
        ray_ok: 0,
    };
}

/// The first own gun of the last frame drawn: its presented and simulated values, its lock (C's paimp_last).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Last {
    /// The frame's tick.
    pub tick: u64,
    /// Joints.
    pub count: u32,
    /// Locked.
    pub locked: i32,
    /// Presented values.
    pub shown: [f32; JOINTS],
    /// Simulated values.
    pub sim: [f32; JOINTS],
}
x4::plain_struct!(Last { tick, count, locked, shown, sim });

impl Last {
    /// All zero.
    pub const ZEROED: Last = Last { tick: 0, count: 0, locked: 0, shown: [0.0; JOINTS], sim: [0.0; JOINTS] };
}
