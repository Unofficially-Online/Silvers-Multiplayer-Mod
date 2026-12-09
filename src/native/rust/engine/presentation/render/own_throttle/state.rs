//! What own throttle keeps. Everything runs on the UI thread: arming, the probe's frame, the HUD's call through
//! GetPlayerSpeed's hook, the status row, and own_predict's call of the motion path (also from the UI thread's frame).
//! The hook's own state (page, entry bytes, X4's Lua API, its counters) stays in C with the hook (c_shared.h).
use x4::{CText, Cell, Flag};

use super::types::{
    Answer, Bank, CHANNELS, FITS, Fit, GRACE_START_TICKS, Held, Level, MOTION_WHYS, Observation, RING,
    Response,
};

/// Arming: whether the module is armed and how.
#[repr(C)]
pub struct Arming {
    /// Armed (UI thread).
    pub armed: Flag,
    /// own_predict's command path takes the predicted throttle (UI thread, at arming).
    pub motion: Flag,
    /// The own slot (UI thread, at arming).
    pub slot: Cell<u32>,
    /// A row every N ticks, 0 none (UI thread, at arming).
    pub rows: Cell<u32>,
    /// Why the last arming or stop happened, "-" none (UI thread).
    pub why: Cell<CText>,
    /// The pins: 0 unchecked, 1 verified, -1 refused (UI thread; checked once).
    pub pins_checked: Cell<i32>,
}

/// The model, learnt in the probe's frame (UI thread).
#[repr(C)]
pub struct Model {
    /// The step-size fits: up, down, wheel, axis.
    pub fits: Cell<[Fit; FITS]>,
    /// The held controls after the records applied up to `held_tick`.
    pub held: Cell<Held>,
    /// The tick of `held`, 0 none.
    pub held_tick: Cell<u64>,
    /// The bank as the last frame read it.
    pub prev: Cell<Bank>,
    /// The tick of `prev`.
    pub prev_tick: Cell<u64>,
    /// `prev` is usable.
    pub prev_valid: Cell<i32>,
    /// What the HUD's call saw, by tick.
    pub observations: Cell<[Observation; RING]>,
    /// The simulation's boost and travel by tick, forward-filled.
    pub levels: Cell<[[Level; RING]; CHANNELS]>,
    /// The tick a channel's intent was refused at, 0 none.
    pub refused_at: Cell<[u64; CHANNELS]>,
    /// The simulation's level at the refusal.
    pub refused_state: Cell<[u8; CHANNELS]>,
    /// Ticks an applied intent may take to show (follows the longest lag).
    pub grace_ticks: Cell<u32>,
    /// The longest lag seen, in ticks.
    pub lag_max_ticks: Cell<u32>,
    /// The fraction's slope per m/s: reverse, 0..1, 1..2, 2..3.
    pub slope: Cell<[f64; 4]>,
    /// Which slopes are known.
    pub slope_known: Cell<[u8; 4]>,
    /// The smoothing rule's error against the bank, smoothed.
    pub smooth_err: Cell<f64>,
    /// The motion path's one-step error, smoothed.
    pub motion_err: Cell<f64>,
    /// Samples of `smooth_err`.
    pub smooth_samples: Cell<u64>,
    /// Samples of `motion_err`.
    pub motion_samples: Cell<u64>,
    /// Key ramps showing vfunc33 after the key step [0] or before it [1].
    pub order: Cell<[u64; 2]>,
    /// The HUD tick the frame last learnt the slope and the confirmations from.
    pub seen_tick: Cell<u64>,
}

/// The response to an own throttle change and the last call's answer (UI thread).
#[repr(C)]
pub struct Shown {
    /// The open response (C's othr_resp).
    pub response: Cell<Response>,
    /// Responses opened.
    pub resp_opened: Cell<u64>,
    /// Calls where the speed number led.
    pub resp_led: Cell<u64>,
    /// The last call's answer (C's othr_last).
    pub last: Cell<Answer>,
    /// A test's game time, 0: the thread's (tests).
    pub now_override_s: Cell<f64>,
    /// The game time one admitted tick advances.
    pub dt_s: Cell<f64>,
    /// The game time at the last frame.
    pub last_now_s: Cell<f64>,
}

/// The counters of the status row (UI thread).
#[repr(C)]
pub struct Counts {
    /// The HUD's calls.
    pub calls: Cell<u64>,
    /// Calls whose answer changed.
    pub adjusted: Cell<u64>,
    /// Calls outside the own slot's presentation.
    pub outside: Cell<u64>,
    /// Calls at a stale tick.
    pub stale: Cell<u64>,
    /// Frames learnt.
    pub frames: Cell<u64>,
    /// Calls whose run was partial.
    pub partial: Cell<u64>,
    /// Calls by abstain cause.
    pub abstains: Cell<[u64; 6]>,
    /// Intents the simulation confirmed, per channel.
    pub confirmed: Cell<[u64; CHANNELS]>,
    /// Intents the simulation refused, per channel.
    pub refused: Cell<[u64; CHANNELS]>,
    /// Intents not seen often enough to judge, per channel.
    pub unseen: Cell<[u64; CHANNELS]>,
    /// Motion paths given.
    pub motion_paths: Cell<u64>,
    /// Motion paths refused for own_predict's better model.
    pub motion_refused: Cell<u64>,
    /// Rows written.
    pub rows_written: Cell<u64>,
    /// Why a motion path was not given (C's othr_motion_why).
    pub motion_why: Cell<[u64; MOTION_WHYS]>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// Arming.
    pub arming: Arming,
    /// The model.
    pub model: Model,
    /// The response and the last answer.
    pub shown: Shown,
    /// The counters.
    pub counts: Counts,
}

/// The one state.
pub static STATE: State = State {
    arming: Arming {
        armed: Flag::new(false),
        motion: Flag::new(false),
        slot: Cell::new(0),
        rows: Cell::new(0),
        why: Cell::new(CText::of(c"-")),
        pins_checked: Cell::new(0),
    },
    model: Model {
        fits: Cell::new([Fit::ZEROED; FITS]),
        held: Cell::new(Held::ZEROED),
        held_tick: Cell::new(0),
        prev: Cell::new(Bank::ZEROED),
        prev_tick: Cell::new(0),
        prev_valid: Cell::new(0),
        observations: Cell::new(
            [Observation { tick: 0, actual: 0.0, targeted: 0.0, mps: 0.0, boost: 0, travel: 0, valid: 0 };
                RING],
        ),
        levels: Cell::new([[Level { tick: 0, state: 0, valid: 0 }; RING]; CHANNELS]),
        refused_at: Cell::new([0; CHANNELS]),
        refused_state: Cell::new([0; CHANNELS]),
        grace_ticks: Cell::new(GRACE_START_TICKS),
        lag_max_ticks: Cell::new(0),
        slope: Cell::new([0.0; 4]),
        slope_known: Cell::new([0; 4]),
        smooth_err: Cell::new(0.0),
        motion_err: Cell::new(0.0),
        smooth_samples: Cell::new(0),
        motion_samples: Cell::new(0),
        order: Cell::new([0; 2]),
        seen_tick: Cell::new(0),
    },
    shown: Shown {
        response: Cell::new(Response::ZEROED),
        resp_opened: Cell::new(0),
        resp_led: Cell::new(0),
        last: Cell::new(Answer::ZEROED),
        now_override_s: Cell::new(0.0),
        dt_s: Cell::new(0.0),
        last_now_s: Cell::new(0.0),
    },
    counts: Counts {
        calls: Cell::new(0),
        adjusted: Cell::new(0),
        outside: Cell::new(0),
        stale: Cell::new(0),
        frames: Cell::new(0),
        partial: Cell::new(0),
        abstains: Cell::new([0; 6]),
        confirmed: Cell::new([0; CHANNELS]),
        refused: Cell::new([0; CHANNELS]),
        unseen: Cell::new([0; CHANNELS]),
        motion_paths: Cell::new(0),
        motion_refused: Cell::new(0),
        rows_written: Cell::new(0),
        motion_why: Cell::new([0; MOTION_WHYS]),
    },
};
