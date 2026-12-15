//! What foot predict keeps. The switches are written on the UI thread at arming; everything else on the render
//! thread. `ARMED` is a hub: render_display reads it by C's name before this module's C position.
use x4::c::c_int;
use x4::{CText, Cell, Flag};

use super::types::{Fit, Mode, PILOT_SLOTS, Pose, ROWS, Slot, StepRow, reset};

x4::hub! {
    /// 1 once gate.foot_predict armed it; read by render_display at every step and frame.
    pub static ARMED: Flag = Flag::new(false) => "fpred_armed";
}

/// C's `int (*)(int counts[2], float sens[2])`: a test's stand-in for X4's input object.
pub type RawTest = Option<extern "C" fn(*mut c_int, *mut f32) -> c_int>;

/// The module's state (C's file-scope variables, in C's order).
#[repr(C, align(16))]
pub struct State {
    /// native_gate_foot_predict's mode; UI thread at arming.
    pub mode: Cell<Mode>,
    /// The diagnostic rows are on; UI thread.
    pub rows_on: Flag,
    /// The stage: off, armed, refused, stopped.
    pub stage: Cell<CText>,
    /// Each slot's walk (slot 0 only for the status row's fallback).
    pub slots: Cell<[Slot; PILOT_SLOTS + 1]>,
    /// Steps sampled.
    pub samples: Cell<u64>,
    /// Steps with a walk.
    pub steps: Cell<u64>,
    /// Paths predicted.
    pub predictions: Cell<u64>,
    /// Paths shorter than the horizon.
    pub short: Cell<u64>,
    /// Resets per reason.
    pub resets: Cell<[u64; reset::RESETS]>,
    /// Frames evaluated.
    pub frames: Cell<u64>,
    /// Frames drawn by stage 2.
    pub drawn: Cell<u64>,
    /// Corrections taken at once.
    pub snaps: Cell<u64>,
    /// Steps without an applied record.
    pub norecord: Cell<u64>,
    /// Lag switches.
    pub lag_switches: Cell<u64>,
    /// Bank starts.
    pub bank_starts: Cell<u64>,
    /// Checks counted.
    pub checked: Cell<u64>,
    /// Corrections averaged.
    pub corr_n: Cell<u64>,
    /// The last step sampled.
    pub last_tick: Cell<u64>,
    /// Large corrections eased.
    pub eased: Cell<u64>,
    /// Guards: seat, stuck, pushed.
    pub guards: Cell<[u64; 3]>,
    /// Walls met.
    pub walls_met: Cell<u64>,
    /// Sum of the place corrections.
    pub corr_m_sum: Cell<f64>,
    /// Largest place correction.
    pub corr_m_max: Cell<f64>,
    /// Sum of the angle corrections.
    pub corr_rad_sum: Cell<f64>,
    /// Largest angle correction.
    pub corr_rad_max: Cell<f64>,
    /// Sum of the place errors.
    pub err_m_sum: Cell<f64>,
    /// Largest place error.
    pub err_m_max: Cell<f64>,
    /// Sum of the angle errors.
    pub err_rad_sum: Cell<f64>,
    /// Largest angle error.
    pub err_rad_max: Cell<f64>,
    /// frame_pose is this frame's.
    pub frame_valid: Flag,
    /// last_pos is there.
    pub last_valid: Flag,
    /// This frame's shown camera.
    pub frame_pose: Cell<Pose>,
    /// The walking camera after the live look and any correction.
    pub last_shown: Cell<Pose>,
    /// A live counter rotation was displayed in this picture.
    pub live_now: Flag,
    /// The walking clock may use a fitted scale if the sign rule is inconclusive.
    pub scale_on: Flag,
    /// Counter fits for yaw and pitch.
    pub raw_fit: Cell<[Fit; 2]>,
    /// Size of the last position correction in metres.
    pub step_cp_m: Cell<f64>,
    /// Size of the last rotation correction in radians.
    pub step_cr_rad: Cell<f64>,
    /// Sequence for taking the correction once per step.
    pub step_n: Cell<u64>,
    /// The last frame's shown place.
    pub last_pos: Cell<[f64; 3]>,
    /// A latency measurement is open.
    pub lat_open: Flag,
    /// The display moved.
    pub lat_disp_done: Flag,
    /// The simulation moved.
    pub lat_sim_done: Flag,
    /// The measurement's tick.
    pub lat_tick: Cell<u64>,
    /// Measurements: display, simulation.
    pub lat_n: Cell<[u64; 2]>,
    /// Measurements timed out.
    pub lat_timeouts: Cell<u64>,
    /// The measurement's QPC start.
    pub lat_t0: Cell<i64>,
    /// The places at the start: shown, simulated.
    pub lat_ref: Cell<[[f64; 3]; 2]>,
    /// Sum of the latencies (ms).
    pub lat_ms: Cell<[f64; 2]>,
    /// Sum of the latencies (ticks).
    pub lat_ticks: Cell<[f64; 2]>,
    /// The diagnostic rows.
    pub ring: Cell<[StepRow; ROWS]>,
    /// The next row's number.
    pub row_seq: Cell<u64>,
    /// The raw mouse counts at the last frame.
    pub raw: Cell<[c_int; 2]>,
    /// The raw counts were read.
    pub raw_ok: Flag,
    /// The raw counts' step.
    pub raw_tick: Cell<u64>,
    /// Frames with the mouse since the step drawn.
    pub live_frames: Cell<u64>,
    /// The mouse sensitivities.
    pub sens: Cell<[f32; 2]>,
    /// Raw counts that matched the next record, per axis.
    pub raw_yes: Cell<[f64; 2]>,
    /// Raw counts against the next record.
    pub raw_against: Cell<[f64; 2]>,
    /// Raw counts the record did not show.
    pub raw_none: Cell<[f64; 2]>,
    /// Tests: in place of X4's input object.
    pub raw_test: Cell<RawTest>,
}

/// The one state.
pub static STATE: State = State {
    mode: Cell::new(Mode::OFF),
    rows_on: Flag::new(false),
    stage: Cell::new(CText::of(c"off")),
    slots: Cell::new([Slot::ZERO; PILOT_SLOTS + 1]),
    samples: Cell::new(0),
    steps: Cell::new(0),
    predictions: Cell::new(0),
    short: Cell::new(0),
    resets: Cell::new([0; reset::RESETS]),
    frames: Cell::new(0),
    drawn: Cell::new(0),
    snaps: Cell::new(0),
    norecord: Cell::new(0),
    lag_switches: Cell::new(0),
    bank_starts: Cell::new(0),
    checked: Cell::new(0),
    corr_n: Cell::new(0),
    last_tick: Cell::new(0),
    eased: Cell::new(0),
    guards: Cell::new([0; 3]),
    walls_met: Cell::new(0),
    corr_m_sum: Cell::new(0.0),
    corr_m_max: Cell::new(0.0),
    corr_rad_sum: Cell::new(0.0),
    corr_rad_max: Cell::new(0.0),
    err_m_sum: Cell::new(0.0),
    err_m_max: Cell::new(0.0),
    err_rad_sum: Cell::new(0.0),
    err_rad_max: Cell::new(0.0),
    frame_valid: Flag::new(false),
    last_valid: Flag::new(false),
    frame_pose: Cell::new(Pose::ZERO),
    last_shown: Cell::new(Pose::ZERO),
    live_now: Flag::new(false),
    scale_on: Flag::new(false),
    raw_fit: Cell::new([Fit::ZERO; 2]),
    step_cp_m: Cell::new(0.0),
    step_cr_rad: Cell::new(0.0),
    step_n: Cell::new(0),
    last_pos: Cell::new([0.0; 3]),
    lat_open: Flag::new(false),
    lat_disp_done: Flag::new(false),
    lat_sim_done: Flag::new(false),
    lat_tick: Cell::new(0),
    lat_n: Cell::new([0; 2]),
    lat_timeouts: Cell::new(0),
    lat_t0: Cell::new(0),
    lat_ref: Cell::new([[0.0; 3]; 2]),
    lat_ms: Cell::new([0.0; 2]),
    lat_ticks: Cell::new([0.0; 2]),
    ring: Cell::new([StepRow::ZERO; ROWS]),
    row_seq: Cell::new(0),
    raw: Cell::new([0; 2]),
    raw_ok: Flag::new(false),
    raw_tick: Cell::new(0),
    live_frames: Cell::new(0),
    sens: Cell::new([0.0; 2]),
    raw_yes: Cell::new([0.0; 2]),
    raw_against: Cell::new([0.0; 2]),
    raw_none: Cell::new([0.0; 2]),
    raw_test: Cell::new(None),
};
