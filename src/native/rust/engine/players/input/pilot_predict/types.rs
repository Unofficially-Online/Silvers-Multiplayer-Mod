//! Pilot predict's records as C lays them out (types.h: the C parts, the tests and own_predict hand them over by
//! pointer) and its constants.

/// The ring of samples and predictions per slot (PREDICT_RING).
pub const RING: usize = 64;
/// The largest display smoothing time constant, ms (PREDICT_TAU_MAX_MS).
pub const TAU_MAX_MS: u32 = 2000;
/// m: a pose block that differs more is not the simulated pose (PREDICT_VIEW_POSITION).
pub const VIEW_POSITION: f64 = 0.01;
/// The rotation rows' largest difference for the same (PREDICT_VIEW_ROTATION).
pub const VIEW_ROTATION: f64 = 1e-4;
/// m: larger display offsets (travel drive) are shown simulated (PREDICT_PRESENT_POSITION).
pub const PRESENT_POSITION: f64 = 200.0;
/// rad (PREDICT_PRESENT_ANGLE).
pub const PRESENT_ANGLE: f64 = 0.5;
/// The parents a camera's attachment is followed up to the slot ship.
pub const CAMERA_DEPTH: usize = 4;

/// The mode (PREDICT_OFF, PREDICT_OBSERVE, PREDICT_PRESENT): off, rows only, or the display moved too.
pub mod mode {
    /// Not armed (PREDICT_OFF).
    pub const OFF: i32 = 0;
    /// Predictions and rows only (PREDICT_OBSERVE).
    pub const OBSERVE: i32 = 1;
    /// The display shows the prediction in slot 10 (PREDICT_PRESENT).
    pub const PRESENT: i32 = 2;
}

/// The kinds of prediction checked (PREDICT_MODEL .. PREDICT_DISPLAY), an index into Entry::made_pose.
pub mod kind {
    /// The fitted model (PREDICT_MODEL).
    pub const MODEL: usize = 0;
    /// Dead reckoning at the rates now (PREDICT_DEAD).
    pub const DEAD: usize = 1;
    /// No prediction: the pose now (PREDICT_NONE).
    pub const NONE: usize = 2;
    /// The smoothed display path (PREDICT_DISPLAY).
    pub const DISPLAY: usize = 3;
    /// How many (PREDICT_KINDS).
    pub const KINDS: usize = 4;
}

/// The model's axes: linear x y z, then the angular solver axes pitch, yaw, roll (PREDICT_AXES).
pub const AXES: usize = 6;
/// The most steps ahead (PREDICT_HORIZON_MAX).
pub const HORIZON_MAX: usize = 30;
/// Samples an axis needs before the model drives it (PREDICT_MIN_SAMPLES).
pub const MIN_SAMPLES: u32 = 20;
/// A fitted change larger than this times the target error is another force (PREDICT_OVERSHOOT).
pub const OVERSHOOT: f64 = 1.25;
/// m/s: float32 zone positions make finite differences this noisy far out (PREDICT_LINEAR_NOISE).
pub const LINEAR_NOISE: f64 = 0.5;
/// rad/s (PREDICT_ANGULAR_NOISE).
pub const ANGULAR_NOISE: f64 = 1e-3;
/// m: a display correction beyond this is cleared (PREDICT_SNAP_POSITION).
pub const SNAP_POSITION: f64 = 50.0;
/// rad (PREDICT_SNAP_ANGLE).
pub const SNAP_ANGLE: f64 = 0.5;
/// A change at least this share of the limit estimate fits the limit (PREDICT_SATURATED).
pub const SATURATED: f64 = 0.9;
/// The limit's step toward a larger change (PREDICT_RISE).
pub const RISE: f64 = 0.5;
/// The limit's step toward a smaller change (PREDICT_SETTLE).
pub const SETTLE: f64 = 0.05;
/// The gain's exponential mean weight (PREDICT_GAIN_ALPHA).
pub const GAIN_ALPHA: f64 = 0.05;
/// The statistics' buckets (PREDICT_BUCKETS).
pub const BUCKETS: usize = 8;

/// pilot_inputs' PILOT_RECORD_BYTES: a record on the wire.
pub const RECORD_BYTES: usize = 28;
/// pilot_inputs' PILOT_LOCAL_RING: the local records ring.
pub const LOCAL_RING: usize = 32;
/// pilot_inputs' PILOT_SOURCE_SCRIPT: the records come from the script.
pub const SOURCE_SCRIPT: u32 = 1;
/// pilot_inputs' PILOT_SOURCE_WIRE: the records come over the wire.
pub const SOURCE_WIRE: u32 = 2;
/// pilot_inputs' PILOT_SLOTS: player slots 1..N.
pub const SLOTS: usize = 8;
/// pilot_inputs' PILOT_MODE_ASSIST: flight assist on.
pub const MODE_ASSIST: u8 = 1;
/// gate.pilot_pending's text buffer: two rings of hex records with their ticks (C's text[]).
pub const PENDING_TEXT: usize = 2 * LOCAL_RING * (2 * RECORD_BYTES + 48);

/// A pose (predict_pose): the place in the parent and the rotation's rows, the local x, y, z axes in parent
/// coordinates.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Pose {
    /// The place.
    pub p: [f64; 3],
    /// The rotation's rows.
    pub r: [f64; 9],
}

impl Pose {
    /// All zero (C's memset).
    pub const ZERO: Pose = Pose { p: [0.0; 3], r: [0.0; 9] };
}

/// The per-axis response model (predict_model).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Model {
    /// The fitted share of the target error reached per step.
    pub gain: [f64; AXES],
    /// The largest change per step upward.
    pub up: [f64; AXES],
    /// The largest change per step downward.
    pub down: [f64; AXES],
    /// The running correlation of target and change (its sign is the axis' sign).
    pub corr: [f64; AXES],
    /// The axis' sign: 1 or -1.
    pub sign: [i32; AXES],
    /// Fitted samples.
    pub samples: [u64; AXES],
    /// Refused samples.
    pub refused: [u64; AXES],
    /// Sign flips.
    pub flips: u64,
}

impl Model {
    /// All zero (C's memset).
    pub const ZERO: Model = Model {
        gain: [0.0; AXES],
        up: [0.0; AXES],
        down: [0.0; AXES],
        corr: [0.0; AXES],
        sign: [0; AXES],
        samples: [0; AXES],
        refused: [0; AXES],
        flips: 0,
    };
}

/// A display correction (predict_offset): a parent-frame translation and a local rotation vector.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Offset {
    /// The translation.
    pub p: [f64; 3],
    /// The rotation vector.
    pub r: [f64; 3],
}

impl Offset {
    /// All zero (C's memset).
    pub const ZERO: Offset = Offset { p: [0.0; 3], r: [0.0; 3] };
}

/// An error statistic (predict_stat).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Stat {
    /// Values added.
    pub n: u64,
    /// Their sum.
    pub sum: f64,
    /// Their squares' sum.
    pub sq: f64,
    /// The largest.
    pub max: f64,
    /// The values per bucket.
    pub bucket: [u64; BUCKETS],
}

impl Stat {
    /// All zero (C's memset).
    pub const ZERO: Stat = Stat { n: 0, sum: 0.0, sq: 0.0, max: 0.0, bucket: [0; BUCKETS] };
}

/// A pilot record (pilot_inputs' pilot_record).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Record {
    /// PILOT_MODE_* bits.
    pub mode: u8,
    /// The buttons.
    pub buttons: u8,
    /// The capture tick's low 16 bits.
    pub capture16: u16,
    /// Q15: x y z pitch yaw roll, then throttle.
    pub q: [i16; 7],
    /// The target.
    pub target: u64,
}

/// One tick of a slot's ring (predict_entry): the sample taken at `tick` and the predictions made for it.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Entry {
    /// The tick this entry is for.
    pub tick: u64,
    /// The parent the pose is in (its address as a number).
    pub frame: u64,
    /// The sample was read.
    pub valid: u32,
    /// `rates` hold the finite differences from the tick before.
    pub rates_valid: u32,
    /// The ship was driven by the records this tick (both applied counters moved by 3).
    pub driven: u32,
    /// X4's pose.
    pub sim: Pose,
    /// The rates by finite difference.
    pub rates: [f64; AXES],
    /// The bank's own velocity fields +0x40..+0x5f as read (frame unknown).
    pub native: [f32; 8],
    /// Predictions for this tick were made.
    pub predicted: u32,
    /// The tick they were made at.
    pub made: u64,
    /// The parent they were made in.
    pub pframe: u64,
    /// The predicted poses, by kind.
    pub made_pose: [Pose; kind::KINDS],
}

impl Entry {
    /// All zero (C's memset).
    pub const ZERO: Entry = Entry {
        tick: 0,
        frame: 0,
        valid: 0,
        rates_valid: 0,
        driven: 0,
        sim: Pose::ZERO,
        rates: [0.0; AXES],
        native: [0.0; 8],
        predicted: 0,
        made: 0,
        pframe: 0,
        made_pose: [Pose::ZERO; kind::KINDS],
    };
}

/// One player slot's prediction (predict_slot). The UI thread's frame writes it; slot 10 on the MoveWorker reads
/// the hand-over and clears `present_ready`; hit_native reads the display pose.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Slot {
    /// Predicted (every slot for the script, this client's slot for the wire).
    pub enabled: u32,
    /// `end` holds the last prediction's end.
    pub have_end: u32,
    /// `applied_prev` holds the counters of the tick before.
    pub applied_known: u32,
    /// The fitted model.
    pub model: Model,
    /// The ring, by tick.
    pub ring: [Entry; RING],
    /// The display path's correction.
    pub correction: Offset,
    /// The last prediction's end pose.
    pub end: Pose,
    /// The pose shown.
    pub display: Pose,
    /// The rates at the end.
    pub end_rates: [f64; AXES],
    /// The tick the end is for.
    pub end_tick: u64,
    /// The tick the display pose was made at.
    pub display_tick: u64,
    /// pilot_inputs' applied counters of the tick before.
    pub applied_prev: [i64; 2],
    /// The position errors, by kind.
    pub pos: [Stat; kind::KINDS],
    /// The angle errors, by kind.
    pub ang: [Stat; kind::KINDS],
    /// Samples read.
    pub samples: u64,
    /// Samples not read.
    pub bad_reads: u64,
    /// Parent changes.
    pub frame_changes: u64,
    /// Ring resets.
    pub resets: u64,
    /// Display corrections cleared.
    pub snaps: u64,
    /// Ticks not driven.
    pub undriven: u64,
    /// Predictions made.
    pub predictions: u64,
    /// Steps without a record.
    pub missing_records: u64,
    /// Predictions checked.
    pub checked: u64,
    /// Predictions made in another parent.
    pub skipped: u64,
    /// The model's last position error.
    pub last_pos: f64,
    /// The model's last angle error.
    pub last_ang: f64,
    /// Pose blocks that held the simulated pose.
    pub view_ok: u64,
    /// Pose blocks that held another.
    pub view_mismatch: u64,
    /// Pose blocks both banks shared.
    pub view_shared: u64,
    /// Pose blocks not read.
    pub view_missing: u64,
    /// Pose blocks cached under another parent.
    pub view_parent: u64,
    /// Display poses beyond the present bounds.
    pub present_bounds: u64,
    /// The largest position difference seen.
    pub view_deviation: f64,
    /// Slot 10 may show `present_shown` once.
    pub present_ready: u32,
    /// The tick of the hand-over.
    pub present_tick: u64,
    /// The simulated pose as the block holds it (xyz of 4 rows).
    pub present_sim: [f32; 12],
    /// The pose to show (xyz of 4 rows).
    pub present_shown: [f32; 12],
}

impl Slot {
    /// All zero (C's memset).
    pub const ZERO: Slot = Slot {
        enabled: 0,
        have_end: 0,
        applied_known: 0,
        model: Model::ZERO,
        ring: [Entry::ZERO; RING],
        correction: Offset::ZERO,
        end: Pose::ZERO,
        display: Pose::ZERO,
        end_rates: [0.0; AXES],
        end_tick: 0,
        display_tick: 0,
        applied_prev: [0; 2],
        pos: [Stat::ZERO; kind::KINDS],
        ang: [Stat::ZERO; kind::KINDS],
        samples: 0,
        bad_reads: 0,
        frame_changes: 0,
        resets: 0,
        snaps: 0,
        undriven: 0,
        predictions: 0,
        missing_records: 0,
        checked: 0,
        skipped: 0,
        last_pos: 0.0,
        last_ang: 0.0,
        view_ok: 0,
        view_mismatch: 0,
        view_shared: 0,
        view_missing: 0,
        view_parent: 0,
        present_bounds: 0,
        view_deviation: 0.0,
        present_ready: 0,
        present_tick: 0,
        present_sim: [0.0; 12],
        present_shown: [0.0; 12],
    };
}
