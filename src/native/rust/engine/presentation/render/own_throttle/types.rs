//! The model's constants, the indices of the fits, channels and abstain causes, the records the parts share, and the
//! mirrors of own_predict's held controls and pilot_stock's input records (C's types, field for field).

/// Below this a throttle value is zero (OTHR_ZERO).
pub const ZERO: f64 = 1e-4;
/// Seconds the ramp holds at zero after a crossing (OTHR_ZERO_HOLD; X4's constant input timer lead).
pub const ZERO_HOLD_S: f64 = 0.5;
/// The fits' dimensions (OTHR_DIM).
pub const DIM: usize = 4;
/// Samples a fit needs before it answers (OTHR_READY).
pub const READY_SAMPLES: u64 = 4;
/// The fits' forgetting factor (OTHR_LAMBDA).
pub const LAMBDA: f64 = 0.995;
/// The fits' prior variance (OTHR_P0).
pub const P0: f64 = 1e6;
/// Above this covariance trace the fits stop forgetting (OTHR_P_TRACE).
pub const P_TRACE: f64 = 1e9;
/// The fits' one-step error and step size: a short memory (OTHR_FAST).
pub const FAST: f64 = 0.3;
/// The rings' length in ticks (OTHR_RING).
pub const RING: usize = 64;
/// The grace's floor in ticks (OTHR_GRACE_MIN).
pub const GRACE_MIN_TICKS: u32 = 3;
/// The grace's ceiling in ticks (OTHR_GRACE_MAX).
pub const GRACE_MAX_TICKS: u32 = 12;
/// The grace at arming, in ticks (C's othr_grace = 6).
pub const GRACE_START_TICKS: u32 = 6;
/// Ticks a refusal stands while the simulation's level stays (OTHR_REFUSE_HOLD).
pub const REFUSE_HOLD_TICKS: u64 = 150;
/// The motion path's longest horizon (OTHR_PATH_MAX = OPRED_HORIZON_MAX).
pub const PATH_MAX: u32 = 30;
/// m/s: the drawn ship's lead is at least this (OTHR_DV_MIN).
pub const DV_MIN_MPS: f64 = 0.5;
/// m/s per tick: the simulated ship speeds up or slows down (OTHR_ACCEL_MIN).
pub const ACCEL_MIN_MPS: f64 = 0.2;
/// m/s: the lead's speed only below travel speeds (OTHR_DV_SPEED_MAX).
pub const DV_SPEED_MAX_MPS: f64 = 800.0;
/// Of the max speed: the response has reached the setpoint's speed (OTHR_RESP_REACHED).
pub const RESP_REACHED: f64 = 0.005;
/// Ticks after the last pending input before a response that does not speed up ends (OTHR_RESP_GRACE).
pub const RESP_GRACE_TICKS: u64 = 15;
/// Ticks a response lasts at most after its last pending input (OTHR_RESP_MAX).
pub const RESP_MAX_TICKS: u64 = 900;
/// Smoothing samples before the motion path is given (OTHR_MOTION_READY).
pub const MOTION_READY_SAMPLES: u64 = 30;
/// The causes the motion path was not given (othr_motion_why).
pub const MOTION_WHYS: usize = 5;

/// pilot_stock's action events (PSTK_ACTION).
pub const KIND_ACTION: u8 = 0;
/// pilot_stock's state events: held 1, released 0 (PSTK_STATE).
pub const KIND_STATE: u8 = 1;
/// pilot_stock's range events: the float's bits (PSTK_RANGE).
pub const KIND_RANGE: u8 = 2;
/// pilot_stock's ring of records (PSTK_RING): a fold older than half of it starts again from nothing.
pub const RECORD_RING: u64 = 64;
/// own_predict's long memory for its readiness comparisons (OPRED_SLOW).
pub const OPRED_SLOW: f64 = 0.002;
/// The game's player slots (pilot_inputs' PILOT_SLOTS).
pub const PILOT_SLOTS: u32 = 8;

/// The fit of a held accelerate key (OTHR_FIT_UP).
pub const FIT_UP: usize = 0;
/// The fit of a held decelerate key (OTHR_FIT_DOWN).
pub const FIT_DOWN: usize = 1;
/// The fit of a wheel step (OTHR_FIT_WHEEL).
pub const FIT_WHEEL: usize = 2;
/// The fit of the throttle axis (OTHR_FIT_AXIS).
pub const FIT_AXIS: usize = 3;
/// How many fits (OTHR_FITS).
pub const FITS: usize = 4;
/// The boost channel (OTHR_BOOST).
pub const BOOST: usize = 0;
/// The travel channel (OTHR_TRAVEL).
pub const TRAVEL: usize = 1;
/// How many channels (OTHR_CHANNELS).
pub const CHANNELS: usize = 2;
/// The bank could not be read (OTHR_ABSTAIN_READ).
pub const ABSTAIN_READ: u32 = 0;
/// Flight control is off (OTHR_ABSTAIN_FLIGHT).
pub const ABSTAIN_FLIGHT: u32 = 1;
/// The autopilot flies (OTHR_ABSTAIN_AUTOPILOT).
pub const ABSTAIN_AUTOPILOT: u32 = 2;
/// Match speed is on (OTHR_ABSTAIN_MATCH).
pub const ABSTAIN_MATCH: u32 = 3;
/// The ship is on a highway (OTHR_ABSTAIN_HIGHWAY).
pub const ABSTAIN_HIGHWAY: u32 = 4;
/// Flight assist is off: the strafe's z is the desired throttle (OTHR_ABSTAIN_ASSIST).
pub const ABSTAIN_ASSIST: u32 = 5;
/// How many causes; as an answer: the setpoint drives the targeted speed (OTHR_ABSTAINS).
pub const ABSTAINS: u32 = 6;

/// The fits' names in the status row (othr_fit_names).
pub const FIT_NAMES: [&str; FITS] = ["up", "down", "wheel", "axis"];
/// The fits' dimensions in use (othr_fit_dims).
pub const FIT_DIMS: [usize; FITS] = [4, 4, 3, 2];
/// The channels' names in the status row (othr_channel_names).
pub const CHANNEL_NAMES: [&str; CHANNELS] = ["boost", "travel"];
/// The abstain causes' names in the status row (othr_abstain_names).
pub const ABSTAIN_NAMES: [&str; ABSTAINS as usize] =
    ["read", "flight", "autopilot", "match", "highway", "assist"];

/// One recursive least-squares fit of a step size (C's othr_fit).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Fit {
    /// The weights.
    pub w: [f64; DIM],
    /// The covariance, row by row.
    pub p: [f64; DIM * DIM],
    /// The one-step error, smoothed.
    pub err: f64,
    /// What holding the setpoint would have missed by, smoothed (the readiness baseline).
    pub base: f64,
    /// Samples learnt.
    pub samples: u64,
    /// Never written (C's field).
    pub used: u64,
}
x4::plain_struct!(Fit { w, p, err, base, samples, used });

impl Fit {
    /// A fit of zeros.
    pub const ZEROED: Fit =
        Fit { w: [0.0; DIM], p: [0.0; DIM * DIM], err: 0.0, base: 0.0, samples: 0, used: 0 };
}

/// The bank fields this reads (C's othr_bank: slot 1 the canonical bank, slots 2..N their stores).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Bank {
    /// The setpoint.
    pub s: f32,
    /// The desired throttle.
    pub desired: f32,
    /// The smoothed throttle.
    pub smoothed: f32,
    /// The setpoint's floor.
    pub lo: f32,
    /// The setpoint's ceiling.
    pub hi: f32,
    /// The last step.
    pub step: f32,
    /// The ramp base.
    pub m: f32,
    /// The strafe's z.
    pub linear_z: f32,
    /// The smoothing rate up per second.
    pub up: f32,
    /// The smoothing rate down per second.
    pub down: f32,
    /// The game time the hold at zero ends.
    pub hold_until: f64,
    /// The autopilot's ship ID (0 none).
    pub autopilot: u64,
    /// Flight control is on.
    pub flight: u8,
    /// Match speed is on.
    pub match_speed: u8,
    /// The full stop's two bytes.
    pub stop: [u8; 2],
    /// On a highway.
    pub highway: u8,
    /// C's tail padding.
    pub pad: [u8; 3],
}
x4::plain_struct!(Bank {
    s,
    desired,
    smoothed,
    lo,
    hi,
    step,
    m,
    linear_z,
    up,
    down,
    hold_until,
    autopilot,
    flight,
    match_speed,
    stop,
    highway,
    pad
});

impl Bank {
    /// A bank of zeros (C's memset).
    pub const ZEROED: Bank = Bank {
        s: 0.0,
        desired: 0.0,
        smoothed: 0.0,
        lo: 0.0,
        hi: 0.0,
        step: 0.0,
        m: 0.0,
        linear_z: 0.0,
        up: 0.0,
        down: 0.0,
        hold_until: 0.0,
        autopilot: 0,
        flight: 0,
        match_speed: 0,
        stop: [0; 2],
        highway: 0,
        pad: [0; 3],
    };
}

/// One run of the setpoint through the pending records (C's othr_run).
#[derive(Clone, Copy, Default)]
pub struct Run {
    /// The setpoint.
    pub s: f64,
    /// The setpoint's floor.
    pub lo: f64,
    /// The setpoint's ceiling.
    pub hi: f64,
    /// The ramp base.
    pub m: f64,
    /// The last step.
    pub step: f64,
    /// Seconds left of the hold at zero.
    pub hold: f64,
    /// The smoothed throttle.
    pub smoothed: f64,
    /// The smoothing rate up per second.
    pub up: f64,
    /// The smoothing rate down per second.
    pub down: f64,
    /// The desired throttle.
    pub desired: f64,
    /// Accelerate held.
    pub acc: u8,
    /// Decelerate held.
    pub dec: u8,
    /// Full forward held.
    pub full_forward: u8,
    /// Boost on.
    pub boost_on: u8,
    /// Boost is a toggle (X4's option).
    pub toggle: u8,
    /// Inputs the run could not model.
    pub partial: u32,
}

/// What the HUD's own call saw at a tick: the simulation's answers (C's othr_obs).
#[allow(dead_code)] // C writes every field and reads only tick, actual and valid
#[derive(Clone, Copy, Default)]
pub struct Observation {
    /// The tick.
    pub tick: u64,
    /// The actual speed fraction.
    pub actual: f32,
    /// The targeted speed fraction.
    pub targeted: f32,
    /// The speed in m/s.
    pub mps: f64,
    /// Boosting.
    pub boost: u8,
    /// In travel.
    pub travel: u8,
    /// Written.
    pub valid: u8,
}

/// A channel's level at a tick (C's othr_level).
#[derive(Clone, Copy, Default)]
pub struct Level {
    /// The tick.
    pub tick: u64,
    /// The level.
    pub state: u8,
    /// Written.
    pub valid: u8,
}

/// The response to an own throttle change (C's othr_response).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Response {
    /// The tick of the last pending input that moved the predicted setpoint.
    pub last: u64,
    /// The predicted setpoint (the target's speed fraction).
    pub target: f64,
    /// Open.
    pub active: i32,
    /// C's tail padding.
    pub pad: [u8; 4],
}
x4::plain_struct!(Response { last, target, active, pad });

impl Response {
    /// A closed response of zeros.
    pub const ZEROED: Response = Response { last: 0, target: 0.0, active: 0, pad: [0; 4] };
}

/// The last call's answer, for the rows (C's othr_answer).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Answer {
    /// The HUD tick.
    pub tick: u64,
    /// The bank's setpoint.
    pub s_sim: f64,
    /// The predicted setpoint.
    pub s_shown: f64,
    /// The simulation's targeted answer.
    pub t_sim: f64,
    /// The targeted answer shown.
    pub t_shown: f64,
    /// The simulation's actual answer.
    pub actual_sim: f64,
    /// The actual answer shown.
    pub actual_shown: f64,
    /// The simulation's m/s.
    pub mps_sim: f64,
    /// The m/s shown.
    pub mps_shown: f64,
    /// The drawn ship's lead in m/s.
    pub dv: f64,
    /// The simulation's boost.
    pub b_sim: i32,
    /// The boost shown.
    pub b_shown: i32,
    /// The simulation's travel.
    pub tr_sim: i32,
    /// The travel shown.
    pub tr_shown: i32,
    /// Something differed or an intent stood.
    pub valid: i32,
    /// The HUD's calls at this tick.
    pub calls: u32,
    /// The simulated m/s's lowest at this tick.
    pub mps_lo: f64,
    /// The simulated m/s's highest at this tick.
    pub mps_hi: f64,
    /// The shown m/s's lowest at this tick.
    pub shown_lo: f64,
    /// The shown m/s's highest at this tick.
    pub shown_hi: f64,
    /// The response was open.
    pub resp: i32,
    /// C's padding before the double.
    pub pad: [u8; 4],
    /// The response's target.
    pub resp_target: f64,
}
x4::plain_struct!(Answer {
    tick,
    s_sim,
    s_shown,
    t_sim,
    t_shown,
    actual_sim,
    actual_shown,
    mps_sim,
    mps_shown,
    dv,
    b_sim,
    b_shown,
    tr_sim,
    tr_shown,
    valid,
    calls,
    mps_lo,
    mps_hi,
    shown_lo,
    shown_hi,
    resp,
    pad,
    resp_target
});

impl Answer {
    /// An answer of zeros.
    pub const ZEROED: Answer = Answer {
        tick: 0,
        s_sim: 0.0,
        s_shown: 0.0,
        t_sim: 0.0,
        t_shown: 0.0,
        actual_sim: 0.0,
        actual_shown: 0.0,
        mps_sim: 0.0,
        mps_shown: 0.0,
        dv: 0.0,
        b_sim: 0,
        b_shown: 0,
        tr_sim: 0,
        tr_shown: 0,
        valid: 0,
        calls: 0,
        mps_lo: 0.0,
        mps_hi: 0.0,
        shown_lo: 0.0,
        shown_hi: 0.0,
        resp: 0,
        pad: [0; 4],
        resp_target: 0.0,
    };
}

/// own_predict's held controls after records (its opred_held; lengths OPRED_RANGES, OPRED_STATES, OPRED_CURSOR).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Held {
    /// The ranges.
    pub range: [f32; 7],
    /// The replayed states, in pilot_stock's replay order.
    pub state: [u8; 26],
    /// C's padding before the floats.
    pub pad: [u8; 2],
    /// The cursor.
    pub cursor: [f32; 3],
}
x4::plain_struct!(Held { range, state, pad, cursor });

impl Held {
    /// Nothing held (C's memset).
    pub const ZEROED: Held = Held { range: [0.0; 7], state: [0; 26], pad: [0; 2], cursor: [0.0; 3] };
}

/// One input event of a record (pilot_stock's pstk_event).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Event {
    /// PSTK_ACTION, PSTK_STATE, PSTK_RANGE or PSTK_SPACE.
    pub kind: u8,
    /// C's padding before the ID.
    pub pad: u8,
    /// X4's input ID.
    pub id: u16,
    /// state/space 0|1, range: the float's bits, action 0.
    pub value: u32,
}
x4::plain_struct!(Event { kind, pad, id, value });

/// One tick's input record of a slot (pilot_stock's pstk_record; events PSTK_EVENTS_MAX).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Record {
    /// The record's flags.
    pub flags: u8,
    /// C's padding.
    pub pad0: u8,
    /// The capture tick's low 16 bits.
    pub capture16: u16,
    /// The cursor.
    pub cursor: [f32; 3],
    /// The aim.
    pub aim: [f32; 3],
    /// The steering mode.
    pub steer: u8,
    /// The view.
    pub view: u8,
    /// C's padding.
    pub pad1: [u8; 2],
    /// The field of view.
    pub fov: f32,
    /// C's padding.
    pub pad2: [u8; 4],
    /// The target.
    pub target: u64,
    /// The events in use.
    pub count: u32,
    /// The events.
    pub events: [Event; 31],
    /// C's padding.
    pub pad3: [u8; 4],
    /// The pick.
    pub pick: u64,
    /// The pick's point.
    pub pick_point: [f32; 4],
    /// The pick's vector.
    pub pick_vector: [f32; 4],
    /// The pick's distance.
    pub pick_distance: f32,
    /// A ledger follows.
    pub has_ledger: u8,
    /// C's padding.
    pub pad4: [u8; 3],
    /// The ledger.
    pub ledger: u32,
    /// C's tail padding.
    pub pad5: [u8; 4],
}
x4::plain_struct!(Record {
    flags,
    pad0,
    capture16,
    cursor,
    aim,
    steer,
    view,
    pad1,
    fov,
    pad2,
    target,
    count,
    events,
    pad3,
    pick,
    pick_point,
    pick_vector,
    pick_distance,
    has_ledger,
    pad4,
    ledger,
    pad5
});

impl Record {
    /// An empty record (the out-parameter before a read).
    pub const ZEROED: Record = Record {
        flags: 0,
        pad0: 0,
        capture16: 0,
        cursor: [0.0; 3],
        aim: [0.0; 3],
        steer: 0,
        view: 0,
        pad1: [0; 2],
        fov: 0.0,
        pad2: [0; 4],
        target: 0,
        count: 0,
        events: [Event { kind: 0, pad: 0, id: 0, value: 0 }; 31],
        pad3: [0; 4],
        pick: 0,
        pick_point: [0.0; 4],
        pick_vector: [0.0; 4],
        pick_distance: 0.0,
        has_ledger: 0,
        pad4: [0; 3],
        ledger: 0,
        pad5: [0; 4],
    };

    /// The events in use (count bounded by the array: a count past it is never written by pilot_stock).
    pub fn events(&self) -> &[Event] {
        &self.events[..(self.count as usize).min(self.events.len())]
    }
}
