//! Own predict's sizes and rules, and the two fitted models the C parts and the tests hold in pilot slots' records
//! (the command model, an axis's response model), laid out as the C's opred_command and opred_axis.
use core::ffi::{c_int, c_uint};

use x4::data::{player, player_controller, player_input};

/// Steps a slot's ring holds (OPRED_RING).
pub const RING: usize = 64;
/// Reset reasons: read, parent, jump, ship, dead (OPRED_RESETS).
pub const RESETS: usize = 5;
/// The error histograms' buckets (OPRED_BUCKETS).
pub const BUCKETS: usize = 8;
/// Off: drawn as simulated (OPRED_OFF).
pub const MODE_OFF: c_int = 0;
/// Rows only (OPRED_OBSERVE).
pub const MODE_OBSERVE: c_int = 1;
/// The prediction drawn (OPRED_PRESENT).
pub const MODE_PRESENT: c_int = 2;
/// Present's pointer swap with the block's own pose: a separation test (OPRED_SWAP).
pub const MODE_SWAP: c_int = 3;
/// The lead's largest cap in ticks (OPRED_HORIZON_MAX).
pub const HORIZON_MAX: u32 = 30;
/// The correction's largest time constant in ms (OPRED_TAU_MAX_MS).
pub const TAU_MAX_MS: u32 = 2000;
/// The cursor outputs held per slot (OPRED_CURSOR).
pub const CURSOR: usize = 3;
/// The stock replay's ranges held per slot (OPRED_RANGES).
pub const RANGES: usize = 7;
/// The stock replay's states held per slot (OPRED_STATES).
pub const STATES: usize = 26;
/// The features of the held controls: cursor, ranges, states (OPRED_FEATURES).
pub const FEATURES: usize = CURSOR + RANGES + STATES;
/// The command channels X4's flight control reads (OPRED_CHANNELS).
pub const CHANNELS: usize = 7;
/// The command model's inputs: the previous channels, the features and a constant (OPRED_CMD_DIM).
pub const CMD_DIM: usize = CHANNELS + FEATURES + 1;
/// The ship's axes: three linear, three angular (OPRED_AXES).
pub const AXES: usize = 6;
/// An axis model's inputs: the previous velocity, the channels and a constant (OPRED_AXIS_DIM).
pub const AXIS_DIM: usize = CHANNELS + 2;
/// Samples before a model may be used (OPRED_READY).
pub const READY: u64 = 30;
/// A model is used once its error is below this share of holding's (OPRED_BETTER).
pub const BETTER: f64 = 0.9;
/// The readiness comparison's rate: long memory, maneuvers dominate it (OPRED_SLOW).
pub const SLOW: f64 = 0.002;
/// The outlier scale's rate (OPRED_FAST).
pub const FAST: f64 = 0.05;
/// The least squares' forgetting factor (OPRED_LAMBDA).
pub const LAMBDA: f64 = 0.999;
/// The least squares' starting diagonal (OPRED_P0).
pub const P0: f64 = 1000.0;
/// No forgetting while the trace is above this: no wind-up without excitation (OPRED_P_TRACE).
pub const P_TRACE: f64 = 1e7;
/// An outlier's squared residual is over this many times the mean square: 4 sigma (OPRED_OUTLIER).
pub const OUTLIER: f64 = 16.0;
/// ... and over this share of the step's squared change is unexplained (OPRED_UNEXPLAINED).
pub const UNEXPLAINED: f64 = 0.25;
/// Refusing more often than this (about three steps in a row): the model is wrong (OPRED_REFUSING).
pub const REFUSING: f64 = 0.12;
/// The envelope's decay per step (OPRED_ENVELOPE_DECAY).
pub const ENVELOPE_DECAY: f64 = 0.9999;
/// The envelope's margin in a prediction (OPRED_ENVELOPE_MARGIN).
pub const ENVELOPE_MARGIN: f64 = 1.0;
/// An established envelope grows by at most this factor per step (OPRED_ENVELOPE_GROWTH).
pub const ENVELOPE_GROWTH: f64 = 1.5;
/// A change this close to the envelope is an acceleration limit, not fitted (OPRED_SATURATED).
pub const SATURATED: f64 = 0.8;
/// The least squares' smallest accepted denominator (the C's literal 1e-12).
pub const DEN_MIN: f64 = 1e-12;
/// A channel counts as moved beyond this change in a step (the C's literal 1e-6).
pub const MOVED: f64 = 1e-6;
/// The share of a channel's seen range a prediction may pass it by (the C's literal 0.1).
pub const RANGE_MARGIN: f64 = 0.1;

/// The command model: per channel, u_now = w [u_prev, phi, 1], fitted by least squares (opred_command).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct CommandModel {
    /// The weights per channel.
    pub w: [[f64; CMD_DIM]; CHANNELS],
    /// The least squares' P, row major.
    pub p: [f64; CMD_DIM * CMD_DIM],
    /// The model's mean square error per channel.
    pub err_model: [f64; CHANNELS],
    /// Holding's mean square error per channel.
    pub err_hold: [f64; CHANNELS],
    /// The lowest value seen per channel.
    pub lo: [f64; CHANNELS],
    /// The highest value seen per channel.
    pub hi: [f64; CHANNELS],
    /// Fitted samples.
    pub samples: u64,
    /// Any sample seen (lo and hi set).
    pub seen: c_uint,
    /// The C struct's tail padding, zeroed with the rest at a reset (not a C field).
    pub pad: c_uint,
}

/// An axis's response model: v_next = w [v_prev, u, 1], its scores and its envelope (opred_axis).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct AxisModel {
    /// The weights.
    pub w: [f64; AXIS_DIM],
    /// The least squares' P, row major.
    pub p: [f64; AXIS_DIM * AXIS_DIM],
    /// The prediction's mean square error (slow).
    pub err_model: f64,
    /// Holding's mean square error (slow).
    pub err_hold: f64,
    /// The prediction's mean square error (fast: the outlier scale).
    pub err_fast: f64,
    /// The largest rise [0] and fall [1] per step.
    pub envelope: [f64; 2],
    /// How often the model refuses a sample, a running mean.
    pub refusing: f64,
    /// Fitted samples.
    pub samples: u64,
    /// Samples refused (non-finite or outliers).
    pub refused: u64,
    /// Samples at the envelope, left to the clamp.
    pub saturated: u64,
}

/// Ticks the controls are held for a steady sample of the rate model (OPRED_RATE_STEADY).
pub const RATE_STEADY: u32 = 3;
/// ... and the rate moves less than this fraction (or twice the noise) in each of the last two ticks
/// (OPRED_RATE_STILL).
pub const RATE_STILL: f64 = 0.01;
/// The rate model's starting diagonal of P for its target fit (OPRED_RATE_P0).
pub const RATE_P0: f64 = 100.0;
/// The rate model's starting diagonal of P for its step fit, before the scale to P0 (the C's literal 10.0).
pub const RATE_STEP_P0: f64 = 10.0;
/// The rate model's step weights at a reset: the previous change's, the target's (the C's 0.5 and 0.3).
pub const RATE_STEP_PRIOR: [f64; 2] = [0.5, 0.3];
/// The rate model's target inputs: the channels and a constant.
pub const RATE_DIM: usize = CHANNELS + 1;

/// The rate model of one axis: target = G [u, 1] fitted on steady ticks, and the step dv = w0 dv_prev + w1 (target
/// - v_prev) fitted inside the envelope (opred_rate).
#[derive(Clone, Copy)]
#[repr(C)]
pub struct RateModel {
    /// The target's weights.
    pub g: [f64; RATE_DIM],
    /// The target fit's P, row major.
    pub pg: [f64; RATE_DIM * RATE_DIM],
    /// The step's weights.
    pub w: [f64; 2],
    /// The step fit's P, row major.
    pub pw: [f64; 4],
    /// The largest rise [0] and fall [1] per step.
    pub envelope: [f64; 2],
    /// Mean square h-step displacement error: [0] the axis model, [1] this, [2] constant velocity.
    pub err: [f64; 3],
    /// Steady samples fitted to the target.
    pub steady: u64,
    /// Steps fitted.
    pub fitted: u64,
    /// Predictions scored.
    pub checks: u64,
    /// Steps drawn by this model.
    pub used: u64,
    /// The autopilot flies now: its own scores.
    pub ap: c_uint,
    /// The C struct's padding before ap_err (not a C field).
    pub pad: c_uint,
    /// The autopilot's scores, as err.
    pub ap_err: [f64; 3],
    /// The autopilot's predictions scored.
    pub ap_checks: u64,
}

impl CommandModel {
    /// A zeroed model (C's static storage).
    pub const ZERO: CommandModel = CommandModel {
        w: [[0.0; CMD_DIM]; CHANNELS],
        p: [0.0; CMD_DIM * CMD_DIM],
        err_model: [0.0; CHANNELS],
        err_hold: [0.0; CHANNELS],
        lo: [0.0; CHANNELS],
        hi: [0.0; CHANNELS],
        samples: 0,
        seen: 0,
        pad: 0,
    };
}

impl AxisModel {
    /// A zeroed model (C's static storage).
    pub const ZERO: AxisModel = AxisModel {
        w: [0.0; AXIS_DIM],
        p: [0.0; AXIS_DIM * AXIS_DIM],
        err_model: 0.0,
        err_hold: 0.0,
        err_fast: 0.0,
        envelope: [0.0; 2],
        refusing: 0.0,
        samples: 0,
        refused: 0,
        saturated: 0,
    };
}

impl RateModel {
    /// A zeroed model (C's static storage).
    pub const ZERO: RateModel = RateModel {
        g: [0.0; RATE_DIM],
        pg: [0.0; RATE_DIM * RATE_DIM],
        w: [0.0; 2],
        pw: [0.0; 4],
        envelope: [0.0; 2],
        err: [0.0; 3],
        steady: 0,
        fitted: 0,
        checks: 0,
        used: 0,
        ap: 0,
        pad: 0,
        ap_err: [0.0; 3],
        ap_checks: 0,
    };
}

/// The steps of the longest horizon, as an array length (OPRED_HORIZON_MAX).
pub const HORIZON_STEPS: usize = HORIZON_MAX as usize;
/// A path of constant velocity (OPRED_PATH_DEAD).
pub const PATH_DEAD: c_int = 0;
/// The chosen model per axis: the rate model where used, else the axis model (OPRED_PATH_CHOSEN).
pub const PATH_CHOSEN: c_int = 1;
/// The axis models where ready (OPRED_PATH_AXIS).
pub const PATH_AXIS: c_int = 2;
/// The rate models where ready (OPRED_PATH_RATE).
pub const PATH_RATE: c_int = 3;
/// The h-step error means' rate: about 100 predictions (OPRED_RATE_SCORE).
pub const RATE_SCORE: f64 = 0.01;
/// rad/s: a prediction tells the turn models apart when the rate changed by this over the horizon
/// (OPRED_TOLD_RATE).
pub const TOLD_RATE: f64 = 0.02;
/// rad: ... or when they differ by this (OPRED_TOLD_ANGLE).
pub const TOLD_ANGLE: f64 = 0.002;
/// A run's remaining steps below this are none (the C's literal 1e-9).
pub const RUN_STEP_MIN: f64 = 1e-9;
/// The channels a key puts a share on: yaw, pitch, roll, strafing x, y (OPRED_KEYED).
pub const KEYED: usize = 5;
/// Their channel numbers (opred_keyed).
pub const KEYED_CHANNELS: [usize; KEYED] = [0, 1, 2, 4, 5];
/// A channel is its sum when they differ by less than this (the C's literal 2e-3).
pub const SUM_SAME: f64 = 2e-3;
/// The stick or a key is out when the sum differs from the mouse's share by more (the C's literal 0.02).
pub const SUM_OUT: f64 = 0.02;
/// The ship counts as rolled beyond this roll command or mouse roll (the C's literal 1e-4).
pub const ROLLED: f64 = 1e-4;

/// A turning or strafing key: X4's input state id and what it puts on each keyed channel while held.
#[derive(Clone, Copy)]
pub struct KeyShare {
    /// X4's input state id.
    pub id: u16,
    /// Its share per keyed channel.
    pub share: [i8; KEYED],
}

/// The keys in the C's order (opred_keys; ids in decimal: 18 and 19 roll, 112..119 the diagonal keys).
pub const KEYS: [KeyShare; 18] = [
    KeyShare { id: 2, share: [-1, 0, 0, 0, 0] },
    KeyShare { id: 3, share: [1, 0, 0, 0, 0] },
    KeyShare { id: 4, share: [0, -1, 0, 0, 0] },
    KeyShare { id: 5, share: [0, 1, 0, 0, 0] },
    KeyShare { id: 18, share: [0, 0, 1, 0, 0] },
    KeyShare { id: 19, share: [0, 0, -1, 0, 0] },
    KeyShare { id: 6, share: [0, 0, 0, 0, -1] },
    KeyShare { id: 7, share: [0, 0, 0, 0, 1] },
    KeyShare { id: 8, share: [0, 0, 0, 1, 0] },
    KeyShare { id: 9, share: [0, 0, 0, -1, 0] },
    KeyShare { id: 112, share: [-1, -1, 0, 0, 0] },
    KeyShare { id: 113, share: [1, -1, 0, 0, 0] },
    KeyShare { id: 114, share: [-1, 1, 0, 0, 0] },
    KeyShare { id: 115, share: [1, 1, 0, 0, 0] },
    KeyShare { id: 116, share: [0, 0, 0, 1, -1] },
    KeyShare { id: 117, share: [0, 0, 0, 1, 1] },
    KeyShare { id: 118, share: [0, 0, 0, -1, -1] },
    KeyShare { id: 119, share: [0, 0, 0, -1, 1] },
];

/// rad: the rotation correction's snap bound (OPRED_SNAP_ANGLE).
pub const SNAP_ANGLE: f64 = 0.35;
/// m per step: the cap's least move (OPRED_CAP_STEP_MIN).
pub const CAP_STEP_MIN: f64 = 5.0;
/// m: no lead beyond this model offset; near large objects the position lead's cap (OPRED_LEAD_POSITION).
pub const LEAD_POSITION: f64 = 300.0;
/// m: slot 10 finds the sampled block (OPRED_SAME_POSITION).
pub const SAME_POSITION: f64 = 0.01;
/// ... and its rotation (OPRED_SAME_ROTATION).
pub const SAME_ROTATION: f64 = 1e-4;
/// A path position this close to a whole step is that step (the C's literal 1e-9).
pub const ALONG_SAME: f64 = 1e-9;
/// m/s: a zone border is flown over; slower, a parent change may be a dock (OPRED_CARRY_MIN).
pub const CARRY_MIN: f64 = 30.0;
/// m/s: superhighways, no lead (OPRED_SPEED_SUSPEND).
pub const SPEED_SUSPEND: f64 = 8000.0;
/// Steps after a carry the new zone's large objects may still be unknown: the lead's cap waits
/// (OPRED_CARRY_CLEAR).
pub const CARRY_CLEAR: u64 = 3;

/// m per step: a sample that holds the previous one while the ship moved this much is stale (OPRED_STALE_MOTION).
pub const STALE_MOTION: f64 = 1.0;
/// m off the previous step's velocity: a jump (OPRED_TELEPORT) ...
pub const TELEPORT: f64 = 50.0;
/// ... plus this many steps of the ship's own motion (OPRED_TELEPORT_STEPS).
pub const TELEPORT_STEPS: f64 = 1.5;
/// m/s: the lead resumes below this (OPRED_SPEED_RESUME).
pub const SPEED_RESUME: f64 = 6000.0;
/// rad: no lead with the model's turn beyond this (OPRED_LEAD_ANGLE).
pub const LEAD_ANGLE: f64 = 0.6;
/// m: a prediction that came due further off (plus TRUST_LEAD of the lead) stops the lead (OPRED_TRUST_POSITION).
pub const TRUST_POSITION: f64 = 50.0;
/// The lead's share of that bound (OPRED_TRUST_LEAD).
pub const TRUST_LEAD: f64 = 0.15;
/// The horizon's change per step (OPRED_RAMP).
pub const RAMP: f64 = 0.5;
/// After a change of predictor the correction decays this much slower (OPRED_SOFT) ...
pub const SOFT: f64 = 3.0;
/// ... for this many steps (OPRED_SOFT_STEPS).
pub const SOFT_STEPS: u64 = 35;
/// m, plus one step of the ship's motion: the position correction's snap bound (OPRED_SNAP_POSITION).
pub const SNAP_POSITION: f64 = 20.0;
/// m, plus a share of a step's motion: a smaller jump is shown at once (OPRED_BAND_POSITION).
pub const BAND_POSITION: f64 = 0.05;
/// rad, plus a share of a step's rotation (OPRED_BAND_ANGLE).
pub const BAND_ANGLE: f64 = 2e-3;
/// That share (OPRED_BAND_FRACTION).
pub const BAND_FRACTION: f64 = 0.1;
/// The position's share with the smooth rule on (OPRED_BAND_MOTION).
pub const BAND_MOTION: f64 = 0.01;
/// The drawn lead reached the horizon within this (the C's literal 1e-9).
pub const HORIZON_REACHED: f64 = 1e-9;
/// Reset reasons (OPRED_RESET_*): the sample unread.
pub const RESET_READ: c_int = 0;
/// The parent changed (not carried).
pub const RESET_PARENT: c_int = 1;
/// A jump.
pub const RESET_JUMP: c_int = 2;
/// Another ship.
pub const RESET_SHIP: c_int = 3;
/// Dead or unresolved.
pub const RESET_DEAD: c_int = 4;
/// Bytes of a pose block slot 10 copies: PosRot and the two words after it (OPRED_BLOCK_BYTES).
pub const BLOCK_BYTES: usize = 0x60;
/// Bytes a pose block holds at least: PosRot (OPRED_BLOCK_MIN).
pub const BLOCK_MIN: usize = 0x40;
/// The bank's processed yaw, pitch and roll, three floats (OPRED_BANK_ROT).
pub const BANK_ROT: u32 = player_controller::global::INPUT_ROTATION.rva;
/// The bank's smoothed throttle, a float (OPRED_BANK_THROTTLE).
pub const BANK_THROTTLE: u32 = player_controller::global::CONTROLS_THROTTLE_SMOOTHED.rva;
/// The bank's strafe, three floats (OPRED_BANK_LINEAR).
pub const BANK_LINEAR: u32 = player_input::global::LINEAR.rva;
/// The bank's flight control byte: the stick steers only with it (OPRED_BANK_FLIGHT).
pub const BANK_FLIGHT: u32 = player_controller::global::INPUT_FLIGHT_CONTROL.rva;
/// The bank's autopilot word, nonzero while the autopilot flies (OPRED_BANK_AUTOPILOT).
pub const BANK_AUTOPILOT: u32 = player::global::AUTOPILOT_SHIP_ID.rva;
