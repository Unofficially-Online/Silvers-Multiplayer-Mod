//! A pilot slot's prediction record and its parts (C's opred_slot, opred_entry, opred_stat, opred_held and
//! pilot_predict's predict_pose / predict_offset), laid out as the C's: the kept C parts write them by pointer.
use core::ffi::c_uint;

use x4::Address;

use super::c_api::PREDICT_KINDS;
use super::types::{
    AXES, AxisModel, BUCKETS, CHANNELS, CURSOR, CommandModel, FEATURES, HORIZON_STEPS, RANGES, RESETS, RING,
    RateModel, STATES,
};

/// A pose in the parent's frame: position, rotation rows (local x, y, z axes) (pilot_predict's predict_pose).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Pose {
    /// Position (m).
    pub p: [f64; 3],
    /// Rotation, row major.
    pub r: [f64; 9],
}

impl Pose {
    /// A zeroed pose (C's static storage).
    pub const ZERO: Pose = Pose { p: [0.0; 3], r: [0.0; 9] };
}

/// A correction: parent-frame translation, local rotation vector (pilot_predict's predict_offset).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Offset {
    /// Translation (m).
    pub p: [f64; 3],
    /// Rotation vector (rad).
    pub r: [f64; 3],
}

impl Offset {
    /// A zeroed correction.
    pub const ZERO: Offset = Offset { p: [0.0; 3], r: [0.0; 3] };
}

/// The controls held at a record: the stock replay's ranges and states, the cursor (opred_held).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Held {
    /// The replay ranges.
    pub range: [f32; RANGES],
    /// The replay states.
    pub state: [u8; STATES],
    /// The cursor.
    pub cursor: [f32; CURSOR],
}

impl Held {
    /// Nothing held.
    pub const ZERO: Held = Held { range: [0.0; RANGES], state: [0; STATES], cursor: [0.0; CURSOR] };
}

/// One step of a slot's ring: the sample and what was predicted for it (opred_entry).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Entry {
    /// The step.
    pub tick: u64,
    /// The step the prediction for it was made at.
    pub made: u64,
    /// The sample is set.
    pub valid: c_uint,
    /// The body rates are set.
    pub rates_valid: c_uint,
    /// The channels are set.
    pub u_valid: c_uint,
    /// X4's own flight drew the step.
    pub flight: c_uint,
    /// A prediction was made for it.
    pub predicted: c_uint,
    /// The drawn pose is set.
    pub display_valid: c_uint,
    /// The per-axis displacements are set.
    pub disp_valid: c_uint,
    /// The sample is the last step continued (stale).
    pub synthetic: c_uint,
    /// The autopilot flew.
    pub autopilot: c_uint,
    /// The simulated pose.
    pub sim: Pose,
    /// The body rates.
    pub rates: [f64; AXES],
    /// The channels.
    pub u: [f64; CHANNELS],
    /// The pose each predictor made for it.
    pub made_pose: [Pose; PREDICT_KINDS],
    /// What the models would have predicted where X4's own flight drew.
    pub made_old: Pose,
    /// made_old is set.
    pub old_valid: c_uint,
    /// The h-step displacement per axis: axis model, rate model, constant velocity.
    pub disp: [[f64; AXES]; 3],
}

impl Entry {
    /// An empty entry.
    pub const ZERO: Entry = Entry {
        tick: 0,
        made: 0,
        valid: 0,
        rates_valid: 0,
        u_valid: 0,
        flight: 0,
        predicted: 0,
        display_valid: 0,
        disp_valid: 0,
        synthetic: 0,
        autopilot: 0,
        sim: Pose::ZERO,
        rates: [0.0; AXES],
        u: [0.0; CHANNELS],
        made_pose: [Pose::ZERO; PREDICT_KINDS],
        made_old: Pose::ZERO,
        old_valid: 0,
        disp: [[0.0; AXES]; 3],
    };
}

/// An error statistic: count, sum, sum of squares, largest, histogram (opred_stat).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Stat {
    /// Values added.
    pub n: u64,
    /// Their sum.
    pub sum: f64,
    /// Their sum of squares.
    pub sq: f64,
    /// The largest.
    pub max: f64,
    /// The histogram by the row's edges.
    pub bucket: [u64; BUCKETS],
}

impl Stat {
    /// An empty statistic.
    pub const ZERO: Stat = Stat { n: 0, sum: 0.0, sq: 0.0, max: 0.0, bucket: [0; BUCKETS] };
}

/// One fitted model bank for a pilot's ship or spacesuit.
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Models {
    /// Fitted command response.
    pub command: CommandModel,
    /// Per-axis predictions.
    pub axis: [AxisModel; AXES],
    /// Per-axis rate response.
    pub rate: [RateModel; AXES],
    /// A model has already been saved for this class.
    pub valid: c_uint,
}

impl Models {
    /// The first class transition starts with no fitted models.
    pub const EMPTY: Self = Self {
        command: CommandModel::ZERO,
        axis: [AxisModel::ZERO; AXES],
        rate: [RateModel::ZERO; AXES],
        valid: 0,
    };
}

/// A pilot slot's prediction: its models, ring, drawn pose, lead and counters (opred_slot; written in slot 6 on
/// the frame thread, read by slot 10 on the same thread).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct Slot {
    /// Predicted at all.
    pub enabled: c_uint,
    /// The local player's own slot.
    pub own: c_uint,
    /// No lead (highway speeds).
    pub suspended: c_uint,
    /// end is set.
    pub have_end: c_uint,
    /// The models are ready.
    pub ready: c_uint,
    /// A prediction came due this step.
    pub checked_now: c_uint,
    /// The slot's ship.
    pub object: Address,
    /// Its parent.
    pub parent: Address,
    /// The command model.
    pub command: CommandModel,
    /// The axes' response models.
    pub axis: [AxisModel; AXES],
    /// The controls held at the last record.
    pub held: Held,
    /// The step of held.
    pub held_tick: u64,
    /// The command model's features.
    pub features: [f64; FEATURES],
    /// The ring of steps.
    pub ring: [Entry; RING],
    /// The drawn correction.
    pub correction: Offset,
    /// The prediction's end pose.
    pub end: Pose,
    /// The drawn pose.
    pub display: Pose,
    /// The newest simulated pose.
    pub sim: Pose,
    /// The body rates at the end.
    pub end_rates: [f64; AXES],
    /// The horizon in effect (steps, ramped).
    pub horizon_steps: f64,
    /// The floats drawn.
    pub shown: [f32; 12],
    /// The simulated floats.
    pub sim_floats: [f32; 12],
    /// The previous step's floats.
    pub prev_floats: [f32; 12],
    /// prev_floats is set.
    pub prev_valid: c_uint,
    /// The step display was made for.
    pub display_tick: u64,
    /// Position error per predictor.
    pub pos: [Stat; PREDICT_KINDS],
    /// Angle error per predictor.
    pub ang: [Stat; PREDICT_KINDS],
    /// The drawn lead's position.
    pub lead_pos: Stat,
    /// The drawn lead's angle.
    pub lead_ang: Stat,
    /// The models' position error where X4's own flight drew.
    pub old_pos: f64,
    /// ... and angle error.
    pub old_ang: f64,
    /// The drawn pose's position error (-1 none).
    pub last_shown_pos: f64,
    /// ... and angle error.
    pub last_shown_ang: f64,
    /// The last position error.
    pub last_pos: f64,
    /// The last angle error.
    pub last_ang: f64,
    /// The lead drawn now (m).
    pub lead_now_pos: f64,
    /// ... (rad).
    pub lead_now_ang: f64,
    /// The position lead's cap (m), lead plus a step while free.
    pub cap: f64,
    /// Steps the cap shortened the drawn lead.
    pub capped: u64,
    /// Clearance answers: unknown, near, clear.
    pub clear: [u64; 3],
    /// Zone borders flown over with the lead kept.
    pub carried: u64,
    /// The cap waits until this step.
    pub carry_until: u64,
    /// The lead waits until this step after a prediction that came due far off.
    pub distrust_until: u64,
    /// Those predictions.
    pub distrusts: u64,
    /// Steps the lead waited.
    pub distrusted: u64,
    /// Samples taken.
    pub samples: u64,
    /// Predictions made.
    pub predictions: u64,
    /// Predictions checked.
    pub checked: u64,
    /// Resets by reason (read, parent, jump, ship, dead).
    pub resets: [u64; RESETS],
    /// Snaps.
    pub snaps: u64,
    /// Bounded corrections.
    pub bounded: u64,
    /// Suspensions.
    pub suspends: u64,
    /// Samples missing.
    pub missing: u64,
    /// Samples missing in a row now.
    pub missing_now: u64,
    /// Actions seen.
    pub actions: u64,
    /// Edges seen.
    pub edges: u64,
    /// Non-finite values met.
    pub nonfinite: u64,
    /// The last step drawn from X4's own flight.
    pub solver_tick: u64,
    /// A change of predictor is eased until this step.
    pub soft_until: u64,
    /// The solver's horizon (steps).
    pub solver_h: c_uint,
    /// The solver drew the step before.
    pub solver_was: c_uint,
    /// The mouse sums differ.
    pub sums_differ: c_uint,
    /// Predictor changes.
    pub switched: u64,
    /// The commands the solver's step expected.
    pub solver_u: [[f64; CHANNELS]; HORIZON_STEPS],
    /// Samples that held the previous step's pose while the ship moved (continued instead).
    pub stale: u64,
    /// ... held it again (it stands).
    pub stopped: u64,
    /// Presented frames of the own ship (slot 10).
    pub frame_n: u64,
    /// Frames that stood still while the ship was faster than 800 m/s.
    pub frame_still: u64,
    /// The frames' drawn steps' sum (m).
    pub frame_sum: f64,
    /// ... and largest (m).
    pub frame_max: f64,
    /// The previous frame's drawn position.
    pub frame_last: [f64; 3],
    /// The previous frame's parent.
    pub frame_parent: Address,
    /// Frames with a turn change counted.
    pub frame_jerk_n: u64,
    /// Their sum of squares (rad^2).
    pub frame_jerk_sq: f64,
    /// Their largest (rad).
    pub frame_jerk_max: f64,
    /// The previous frame's rotation.
    pub frame_rot: [f64; 9],
    /// The previous frame's turn (rad).
    pub frame_turn: f64,
    /// frame_rot is set.
    pub frame_rot_valid: c_uint,
    /// The row's raw part is set (own slot, native_gate_own_predict_rows).
    pub raw_valid: c_uint,
    /// ... X4's own flight drew.
    pub raw_flight: c_uint,
    /// ... the autopilot flew.
    pub raw_autopilot: c_uint,
    /// ... a sample was taken.
    pub raw_sample: c_uint,
    /// ... this step's channels.
    pub raw_u: [f64; CHANNELS],
    /// ... body rates.
    pub raw_v: [f64; AXES],
    /// ... the shown lead.
    pub raw_lead: [f64; AXES],
    /// The axes' rate models.
    pub rate: [RateModel; AXES],
    /// The rate model's last change per axis at the end.
    pub end_dv: [f64; AXES],
    /// The axes drawn by their rate model.
    pub rate_mask: c_uint,
    /// Correction within the bands, eased in over interpolated frames.
    pub band: Offset,
    /// One when flying a spacesuit.
    pub suit: c_uint,
    /// The other class's model bank, only used in refit mode.
    pub other: Models,
    /// Sampled steps in a spacesuit.
    pub suit_ticks: u64,
    /// Changes between classes, including when the first object is a suit.
    pub suit_swaps: u64,
    /// Spacesuit steps drawn using the engine's flight solver.
    pub suit_solver: u64,
}

impl Slot {
    /// A zeroed slot (C's static storage).
    pub const ZERO: Slot = Slot {
        enabled: 0,
        own: 0,
        suspended: 0,
        have_end: 0,
        ready: 0,
        checked_now: 0,
        object: Address::NULL,
        parent: Address::NULL,
        command: CommandModel::ZERO,
        axis: [AxisModel::ZERO; AXES],
        held: Held::ZERO,
        held_tick: 0,
        features: [0.0; FEATURES],
        ring: [Entry::ZERO; RING],
        correction: Offset::ZERO,
        end: Pose::ZERO,
        display: Pose::ZERO,
        sim: Pose::ZERO,
        end_rates: [0.0; AXES],
        horizon_steps: 0.0,
        shown: [0.0; 12],
        sim_floats: [0.0; 12],
        prev_floats: [0.0; 12],
        prev_valid: 0,
        display_tick: 0,
        pos: [Stat::ZERO; PREDICT_KINDS],
        ang: [Stat::ZERO; PREDICT_KINDS],
        lead_pos: Stat::ZERO,
        lead_ang: Stat::ZERO,
        old_pos: 0.0,
        old_ang: 0.0,
        last_shown_pos: 0.0,
        last_shown_ang: 0.0,
        last_pos: 0.0,
        last_ang: 0.0,
        lead_now_pos: 0.0,
        lead_now_ang: 0.0,
        cap: 0.0,
        capped: 0,
        clear: [0; 3],
        carried: 0,
        carry_until: 0,
        distrust_until: 0,
        distrusts: 0,
        distrusted: 0,
        samples: 0,
        predictions: 0,
        checked: 0,
        resets: [0; RESETS],
        snaps: 0,
        bounded: 0,
        suspends: 0,
        missing: 0,
        missing_now: 0,
        actions: 0,
        edges: 0,
        nonfinite: 0,
        solver_tick: 0,
        soft_until: 0,
        solver_h: 0,
        solver_was: 0,
        sums_differ: 0,
        switched: 0,
        solver_u: [[0.0; CHANNELS]; HORIZON_STEPS],
        stale: 0,
        stopped: 0,
        frame_n: 0,
        frame_still: 0,
        frame_sum: 0.0,
        frame_max: 0.0,
        frame_last: [0.0; 3],
        frame_parent: Address::NULL,
        frame_jerk_n: 0,
        frame_jerk_sq: 0.0,
        frame_jerk_max: 0.0,
        frame_rot: [0.0; 9],
        frame_turn: 0.0,
        frame_rot_valid: 0,
        raw_valid: 0,
        raw_flight: 0,
        raw_autopilot: 0,
        raw_sample: 0,
        raw_u: [0.0; CHANNELS],
        raw_v: [0.0; AXES],
        raw_lead: [0.0; AXES],
        rate: [RateModel::ZERO; AXES],
        end_dv: [0.0; AXES],
        rate_mask: 0,
        band: Offset::ZERO,
        suit: 0,
        other: Models::EMPTY,
        suit_ticks: 0,
        suit_swaps: 0,
        suit_solver: 0,
    };
}
