//! Own predict's sizes and rules, and the two fitted models the C parts and the tests hold in pilot slots' records
//! (the command model, an axis's response model), laid out as the C's opred_command and opred_axis.
use core::ffi::{c_int, c_uint};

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
