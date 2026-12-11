//! The own solver's records: a copy of X4's solver block with its call's arguments, what X4 put into the
//! block between two calls, the step notes, the scores, and the predictor's pose as C lays it out.
use x4::data::motion_solver::proposed as solver;

/// The solver block's bytes (C's OSOLV_BYTES).
pub const BLOCK_BYTES: usize = solver::SIZE as usize;
/// The block's 8-byte words (C's OSOLV_WORDS).
pub const WORDS: usize = BLOCK_BYTES / 8;
/// The words a diff compares: the block and the acceleration argument's 32 bytes after it (C's OSOLV_ALL).
pub const ALL: usize = WORDS + 4;
/// Steps kept; the replay horizon is at most RING - 2 (C's OSOLV_RING).
pub const RING: usize = 16;
/// Words recorded per step at most (C's OSOLV_DELTAS).
pub const DELTAS: usize = 768;
/// Words compared at once (C's OSOLV_CHUNK).
pub const CHUNK: usize = 64;
/// The kinds of check (C's OSOLV_KINDS).
pub const KINDS: usize = 6;
/// The bytes of one dump part (C's OSOLV_PART; X4's log cuts a line at 8 KB).
pub const PART: usize = 2048;
/// The size of the stub page (C's 4096 in osolv_alloc_page and osolv_arm).
pub const PAGE: usize = 4096;
/// The bytes of int3 laid under the jump at every arm (C's memset(osolv_page, 0xcc, 64)).
pub const STUB_FILL: u32 = 64;

/// Word classes (C's OSOLV_OTHER, OSOLV_CLOCK, OSOLV_WANTED): bit numbers of a class mask.
pub const CLASS_OTHER: u32 = 0;
/// The block's clock words (+0x08 remainder, +0x10 step time, +0x18 substeps, +0x40 time).
pub const CLASS_CLOCK: u32 = 1;
/// The velocity controllers' wanted velocities and their changed flag.
pub const CLASS_WANTED: u32 = 2;
/// Every class (C's 7u).
pub const CLASS_ALL: u32 = 7;

/// The check kinds (C's OSOLV_REAL .. OSOLV_SHOWN): the replay with everything X4 put in.
pub const KIND_REAL: usize = 0;
/// The replay with only the wanted velocities X4 put in.
pub const KIND_WANT: usize = 1;
/// The path from the recorded commands.
pub const KIND_CHAN: usize = 2;
/// The path from the command model's commands.
pub const KIND_PEND: usize = 3;
/// The predictor's own error where X4's flight drew.
pub const KIND_NOW: usize = 4;
/// The drawn pose's error.
pub const KIND_SHOWN: usize = 5;
/// The kinds' names in the rows (C's osolv_kind_names).
pub const KIND_NAMES: [&str; KINDS] = ["real", "want", "chan", "pend", "now", "shown"];

/// The channel of each axis: linear x y z from x, y and the throttle; pitch yaw roll (C's osolv_channel).
pub const CHANNEL_OF_AXIS: [usize; 6] = [5, 4, 3, 1, 0, 2];

/// A pose as the predictor keeps it (C's predict_pose): the position and the rotation's rows (local x, y, z axes
/// in parent coordinates).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pose {
    /// The position.
    pub p: [f64; 3],
    /// The rotation, row by row.
    pub r: [f64; 9],
}

/// The identity of a pose that no one reads before it is written.
pub const NO_POSE: Pose = Pose { p: [0.0; 3], r: [0.0; 9] };

/// One solver state (C's osolv_state, 102,400 bytes): the block, its pointers into itself moved to the work
/// state's block, and the call's arguments.
#[repr(C, align(16))]
#[derive(Clone, Copy)]
pub struct SolverState {
    /// The block's words.
    pub words: [u64; WORDS],
    /// The acceleration argument's 8 floats, held as the 4 words a diff compares (C indexes them as words
    /// WORDS..ALL).
    pub acceleration: [u64; 4],
    /// The local argument's 8 floats.
    pub local: [f32; 8],
    /// The pose argument's 16 floats.
    pub pose: [f32; 16],
    /// The velocity argument's 8 floats (linear, then angular from lane 4).
    pub velocity: [f32; 8],
}

/// What X4 put in between its call of step tick-1 and that of step tick (C's osolv_delta).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Delta {
    /// The step.
    pub tick: u64,
    /// Recorded (C unsigned).
    pub valid: u32,
    /// Words recorded.
    pub count: u32,
    /// Words that did not fit.
    pub overflow: u32,
    /// What else X4 moved: 1 the pose, 2 the velocity.
    pub foreign: u32,
    /// How far the pose moved (m).
    pub foreign_p: f64,
    /// How far the linear velocity moved (m/s).
    pub foreign_v: f64,
    /// How far the angular velocity moved (rad/s).
    pub foreign_w: f64,
    /// The pose argument before X4's call.
    pub pose: [f32; 16],
    /// The velocity argument before X4's call.
    pub velocity: [f32; 8],
    /// The changed words' indexes.
    pub index: [u16; DELTAS],
    /// The changed words' values.
    pub value: [u64; DELTAS],
}

/// An empty record (C's memset of the records at arm).
pub const NO_DELTA: Delta = Delta {
    tick: 0,
    valid: 0,
    count: 0,
    overflow: 0,
    foreign: 0,
    foreign_p: 0.0,
    foreign_v: 0.0,
    foreign_w: 0.0,
    pose: [0.0; 16],
    velocity: [0.0; 8],
    index: [0; DELTAS],
    value: [0; DELTAS],
};

/// A step's note: the state after X4's call is kept for it (C's osolv_note).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Note {
    /// The step.
    pub tick: u64,
    /// The state is whole (C unsigned).
    pub valid: u32,
    /// Explicit padding (C's implicit one).
    pub pad: u32,
    /// The block X4 called with (an address, compared only).
    pub block: usize,
}

/// An empty note.
pub const NO_NOTE: Note = Note { tick: 0, valid: 0, pad: 0, block: 0 };

/// The score of one kind of check (C's osolv_stat).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Stat {
    /// Checks.
    pub n: u64,
    /// Checks bit for bit equal.
    pub exact: u64,
    /// Sum of the position errors (m).
    pub sum_p: f64,
    /// Sum of the angle errors (rad).
    pub sum_a: f64,
    /// The largest position error.
    pub max_p: f64,
    /// The largest angle error.
    pub max_a: f64,
}

/// An empty score.
pub const NO_STAT: Stat = Stat { n: 0, exact: 0, sum_p: 0.0, sum_a: 0.0, max_p: 0.0, max_a: 0.0 };

/// The controls the predictor held at a step (C's osolv_held_step; the held record is own_predict's opred_held,
/// written and read only by C: 7 floats, 26 bytes, 3 floats).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct HeldStep {
    /// The step.
    pub tick: u64,
    /// own_predict's opred_held, as bytes.
    pub held: [u32; 17],
    /// Explicit tail padding (C's implicit one).
    pub pad: u32,
}

/// An empty held step.
pub const NO_HELD: HeldStep = HeldStep { tick: 0, held: [0; 17], pad: 0 };

/// A step drawn without assist: the ship's velocity through space (C's osolv_free_step).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct FreeStep {
    /// The step.
    pub tick: u64,
    /// The velocity (m/s).
    pub w: [f64; 3],
}

/// An empty free step.
pub const NO_FREE: FreeStep = FreeStep { tick: 0, w: [0.0; 3] };

x4::plain_struct!(SolverState { words, acceleration, local, pose, velocity });
x4::plain_struct!(Delta {
    tick,
    valid,
    count,
    overflow,
    foreign,
    foreign_p,
    foreign_v,
    foreign_w,
    pose,
    velocity,
    index,
    value
});
