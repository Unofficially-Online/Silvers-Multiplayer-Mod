//! The module's constants and records (C's foot_predict/types.h); records C reads are `#[repr(C)]` in C's order.
use x4::Address;
use x4::c::c_int;

/// The correction's decay (ms).
pub const TAU_MS: f64 = 120.0;
/// Rad per unit of mouse look, yaw (pitch: its negative): X4's own value at
/// `x4::data::first_person_controller::global::MOUSE_LOOK_SCALE`, kept as C's literal.
pub const MOUSE: f64 = 0.004;
/// Lead change per step.
pub const RAMP: f64 = 0.5;
/// The path's longest horizon in ticks.
pub const HORIZON_MAX: usize = 24;
/// The walking bank after each applied record (by tick).
pub const HIST: usize = 64;
/// Checks kept (by tick).
pub const CHECKS: usize = 32;
/// Lags the mouse fit tries.
pub const LAGS: usize = 3;
/// M per step: a placement, not a walk.
pub const STEP_M: f64 = 2.0;
/// Rad per step: more than the fastest mouse turn seen.
pub const STEP_RAD: f64 = 1.5;
/// A correction larger than this is no walk's (taken at once), m.
pub const SNAP_M: f64 = 2.5;
/// A correction larger than this is no walk's (taken at once), rad.
pub const SNAP_RAD: f64 = 1.2;
/// A correction eased although it is this large (counted: eased=), m.
pub const BIG_M: f64 = 0.3;
/// A correction eased although it is this large (counted: eased=), rad.
pub const BIG_RAD: f64 = 0.2;
/// Ticks of a turn key's response kept, after its press and after its release.
pub const RESP: usize = 16;
/// The walk begins (got up from a seat): the simulation's own place for this long (s).
pub const SEAT_S: f64 = 0.5;
/// 1/s: the velocity goes this much of the difference towards the wanted one (X4's walk update at 0xd7f8d0 takes
/// dt * 10; no fact yet).
pub const RESPONSE: f64 = 10.0;
/// Walls known.
pub const WALLS: usize = 24;
/// M: an older wall's plane counts this far round its point.
pub const WALL_REACH: f64 = 0.7;
/// S: a wall this fresh holds the path whatever the side distance.
pub const WALL_FRESH_S: f64 = 0.5;
/// M: the place's lead in a cockpit, softly.
pub const SMALL_M: f64 = 0.8;
/// The walk keys moved the player otherwise than walking: its own place for this long (ticks).
pub const GUARD_TICKS: u32 = 10;
/// Held walk keys and less than this part of their speed: something is in the way.
pub const STUCK: f64 = 0.3;
/// Faster than this times the walk's speed (+ PUSHED_M): something moves the player.
pub const PUSHED_K: f64 = 1.25;
/// The pushed test's margin (m/s).
pub const PUSHED_M: f64 = 0.5;
/// The horizontal speeds of the last ticks kept.
pub const SEEN: usize = 32;
/// Held walk keys for this long before standing still counts as stuck (ticks).
pub const STUCK_TICKS: u32 = 3;
/// M/s^2: gaining less than this along the keys' way.
pub const STUCK_ACC: f64 = 3.0;
/// A check counts for readiness this many ticks after it is due, unless a guard came.
pub const COMMIT: u64 = 10;
/// Pending checks kept (by tick).
pub const PEND: usize = 16;
/// The row ring's size.
pub const ROWS: usize = 1024;
/// The speed model's features: forward, back, strafe, run, slow, crouch, both axes.
pub const FEATURES: usize = 7;
/// The run's double tap window (s): X4's value at
/// `x4::data::first_person_controller::global::RUN_DOUBLE_TAP_SECONDS`, kept as C's literal.
pub const TAP_S: f64 = 0.4;
/// The pitch limit before a larger pitch was seen.
pub const PITCH_FLOOR: f64 = 1.2;
/// The pitch limit's cap.
pub const PITCH_CAP: f64 = 1.55;
/// Ticks of unchanged input before a speed or rate sample.
pub const STEADY: usize = 6;
/// Per step: the floor gradient's part across the walk (learned walking other ways).
pub const GRAD_FADE: f64 = 0.995;
/// A key or stick turn's rate dies away within this after its release (s).
pub const QUIET_S: f64 = 0.5;
/// Checks before readiness follows the errors.
pub const READY_N: f64 = 12.0;
/// The fits' forgetting per sample.
pub const FORGET: f64 = 0.995;
/// X4's walking speeds are constants: no forgetting.
pub const SPEED_FORGET: f64 = 1.0;
/// The error means' weight once warmed up.
pub const ERR_ALPHA: f64 = 0.05;
/// The latency's motion threshold (m).
pub const LAT_M: f64 = 0.01;
/// The latency's timeout (ticks).
pub const LAT_TICKS: u64 = 90;
/// Raw mouse counts: a smaller move judges nothing.
pub const RAW_MIN: i32 = 6;

/// Slots 1..N (pilot_inputs' PILOT_SLOTS).
pub const PILOT_SLOTS: usize = 8;
/// A stock record's most events (pilot_stock's PSTK_EVENTS_MAX).
pub const EVENTS_MAX: usize = 31;

x4::c_enum!(
    /// native_gate_foot_predict's mode.
    pub Mode: c_int { OFF = 0, PRESENT = 1, OBSERVE = 2 }
);

/// The walking bank's keys (C's FPRED_FORWARD .. FPRED_RUN_FORWARD).
pub mod key {
    /// Walk forward.
    pub const FORWARD: usize = 0;
    /// Walk back.
    pub const BACK: usize = 1;
    /// Turn left.
    pub const TURN_LEFT: usize = 2;
    /// Turn right.
    pub const TURN_RIGHT: usize = 3;
    /// Look up.
    pub const LOOK_UP: usize = 4;
    /// Look down.
    pub const LOOK_DOWN: usize = 5;
    /// Strafe left.
    pub const STRAFE_LEFT: usize = 6;
    /// Strafe right.
    pub const STRAFE_RIGHT: usize = 7;
    /// Crouch.
    pub const CROUCH: usize = 8;
    /// Walk slowly.
    pub const SLOW: usize = 9;
    /// Run forward (10 is jump, which the walk does not use).
    pub const RUN_FORWARD: usize = 11;
    /// The keys' count.
    pub const KEYS: usize = 12;
}

/// Why the path started again (C's FPRED_RESET_*), the index into the resets counters.
pub mod reset {
    /// The room or anchor changed.
    pub const ROOM: u32 = 0;
    /// A step was missed.
    pub const GAP: u32 = 1;
    /// A step too large for a walk (a placement).
    pub const STEP: u32 = 2;
    /// The walk ended.
    pub const WALK: u32 = 3;
    /// The reasons' count.
    pub const RESETS: usize = 4;
    /// The reasons' names in the status row.
    pub const NAMES: [&str; RESETS] = ["room", "gap", "step", "walk"];
}

/// A pose (render_display's rdisp_xf): parent = local R + t; R's rows are the local axes.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pose {
    /// The rotation's rows.
    pub r: [f64; 9],
    /// The place.
    pub t: [f64; 3],
}

impl Pose {
    /// All zero.
    pub const ZERO: Self = Self { r: [0.0; 9], t: [0.0; 3] };
}

/// One input event of a stock record (pilot_stock's pstk_event).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Event {
    /// Action, state, range or space.
    pub kind: u8,
    /// X4's input id.
    pub id: u16,
    /// State/space 0|1, a range's float bits, an action 0.
    pub value: u32,
}

/// A stock record (pilot_stock's pstk_record), as own_predict hands it out.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Record {
    /// The record's flags.
    pub flags: u8,
    /// The capture's tick, low 16 bits.
    pub capture16: u16,
    /// The cursor.
    pub cursor: [f32; 3],
    /// The aim.
    pub aim: [f32; 3],
    /// The steering mode.
    pub steer: u8,
    /// The view.
    pub view: u8,
    /// The field of view.
    pub fov: f32,
    /// The target.
    pub target: u64,
    /// Events used.
    pub count: u32,
    /// The events.
    pub events: [Event; EVENTS_MAX],
    /// The pick.
    pub pick: u64,
    /// The pick's point.
    pub pick_point: [f32; 4],
    /// The pick's vector.
    pub pick_vector: [f32; 4],
    /// The pick's distance.
    pub pick_distance: f32,
    /// A ledger is there.
    pub has_ledger: u8,
    /// The ledger.
    pub ledger: u32,
}

impl Record {
    /// All zero (C leaves its stack record unset; only what own_predict writes is read).
    pub const ZERO: Self = Self {
        flags: 0,
        capture16: 0,
        cursor: [0.0; 3],
        aim: [0.0; 3],
        steer: 0,
        view: 0,
        fov: 0.0,
        target: 0,
        count: 0,
        events: [Event { kind: 0, id: 0, value: 0 }; EVENTS_MAX],
        pick: 0,
        pick_point: [0.0; 4],
        pick_vector: [0.0; 4],
        pick_distance: 0.0,
        has_ledger: 0,
        ledger: 0,
    };
}

/// The walking bank as X4's handlers write it (fpred_bank).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Bank {
    /// Each key held.
    pub key: [u8; key::KEYS],
    /// Running.
    pub run: u8,
    /// A forward press was seen (the double tap's first).
    pub tapped: u8,
    /// The axes: turn, look, walk, strafe.
    pub axis: [f32; 4],
    /// The mouse this tick: x, y.
    pub mouse: [f32; 2],
    /// The tick of the last forward press.
    pub tap: u64,
}

impl Bank {
    /// All zero (C's memset).
    pub const ZERO: Self =
        Self { key: [0; key::KEYS], run: 0, tapped: 0, axis: [0.0; 4], mouse: [0.0; 2], tap: 0 };
}

/// What one update takes from the bank (fpred_in).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Input {
    /// Forward (-1..1).
    pub fwd: f64,
    /// Strafe right (-1..1).
    pub strafe: f64,
    /// Turn right (-1..1).
    pub turn: f64,
    /// Look up (-1..1).
    pub look: f64,
    /// The mouse: x, y.
    pub mouse: [f64; 2],
    /// Running.
    pub run: u8,
    /// Walking slowly.
    pub slow: u8,
    /// Crouching.
    pub crouch: u8,
    /// Bit 0: forward from the stick, bit 1: strafe from the stick.
    pub analog: u8,
}

impl Input {
    /// All zero (C's memset).
    pub const ZERO: Self = Self {
        fwd: 0.0,
        strafe: 0.0,
        turn: 0.0,
        look: 0.0,
        mouse: [0.0; 2],
        run: 0,
        slow: 0,
        crouch: 0,
        analog: 0,
    };
}

/// A line through the origin, y = k x, with forgetting (fpred_fit).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Fit {
    /// Sum of x x.
    pub sxx: f64,
    /// Sum of x y.
    pub sxy: f64,
    /// Sum of y y.
    pub syy: f64,
    /// Samples.
    pub n: f64,
    /// Samples with x not 0.
    pub moved: f64,
}

impl Fit {
    /// Empty.
    pub const ZERO: Self = Self { sxx: 0.0, sxy: 0.0, syy: 0.0, n: 0.0, moved: 0.0 };
}

/// A path's end due at a tick, against holding the camera (fpred_check).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Check {
    /// The tick it is due (0: none).
    pub due: u64,
    /// The slot's epoch when made.
    pub epoch: u64,
    /// The model's pose there.
    pub model: Pose,
    /// The camera held.
    pub hold: Pose,
}

impl Check {
    /// None.
    pub const ZERO: Self = Self { due: 0, epoch: 0, model: Pose::ZERO, hold: Pose::ZERO };
}

/// The model's and holding's mean error (fpred_err).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct ErrorMean {
    /// Samples.
    pub n: f64,
    /// The model's mean error.
    pub model: f64,
    /// Holding's mean error.
    pub hold: f64,
}

impl ErrorMean {
    /// None.
    pub const ZERO: Self = Self { n: 0.0, model: 0.0, hold: 0.0 };
}

/// The walk the model runs forward (fpred_state).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Walk {
    /// The camera.
    pub pose: Pose,
    /// The velocity.
    pub v: [f64; 3],
    /// The turn and look rates.
    pub rate: [f64; 2],
    /// The turn and look inputs of the tick before.
    pub u_prev: [f64; 2],
    /// The rates at the keys' release.
    pub rel_rate: [f64; 2],
    /// Ticks since the press.
    pub age: [u32; 2],
    /// Ticks since the release.
    pub rel_age: [u32; 2],
}

/// One diagnostic row per step (fpred_row).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct StepRow {
    /// The row's number.
    pub seq: u64,
    /// The step.
    pub tick: u64,
    /// The lag.
    pub lag: u32,
    /// The horizon.
    pub h: u32,
    /// Ticks predicted.
    pub got: u32,
    /// Bit 0: place ready, bit 1: angle ready.
    pub ready: u32,
    /// The inputs as bits.
    pub keys: u32,
    /// The guard's ticks left.
    pub guard: u32,
    /// The lead.
    pub lead: f64,
    /// The speed.
    pub speed: f64,
    /// The place correction (m).
    pub corr_m: f64,
    /// The angle correction (rad).
    pub corr_rad: f64,
    /// The place error's mean (m).
    pub err_m: f64,
    /// The angle error's mean (rad).
    pub err_rad: f64,
    /// The last check's place error (m).
    pub now_m: f64,
    /// The last check's angle error (rad).
    pub now_rad: f64,
    /// The yaw rate.
    pub yaw_rate: f64,
}

impl StepRow {
    /// Empty.
    pub const ZERO: Self = Self {
        seq: 0,
        tick: 0,
        lag: 0,
        h: 0,
        got: 0,
        ready: 0,
        keys: 0,
        guard: 0,
        lead: 0.0,
        speed: 0.0,
        corr_m: 0.0,
        corr_rad: 0.0,
        err_m: 0.0,
        err_rad: 0.0,
        now_m: 0.0,
        now_rad: 0.0,
        yaw_rate: 0.0,
    };
}

/// A wall met (fpred_slot's anonymous walls[] record).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Wall {
    /// The room it is in (compared only; NULL: none).
    pub room: Address,
    /// A point on it.
    pub p: [f64; 3],
    /// Its normal, into the wall.
    pub n: [f64; 3],
    /// The tick it was met.
    pub at: u64,
}

impl Wall {
    /// None.
    pub const ZERO: Self = Self { room: Address::NULL, p: [0.0; 3], n: [0.0; 3], at: 0 };
}

/// A check not yet counted (fpred_slot's anonymous pend[] record).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Pending {
    /// Its tick (0: none).
    pub at: u64,
    /// A guard was on.
    pub guarded: c_int,
    /// The model's place error.
    pub em: f64,
    /// Holding's place error.
    pub eh: f64,
    /// The model's angle error.
    pub am: f64,
    /// Holding's angle error.
    pub ah: f64,
}

impl Pending {
    /// None.
    pub const ZERO: Self = Self { at: 0, guarded: 0, em: 0.0, eh: 0.0, am: 0.0, ah: 0.0 };
}

/// Turns remaining in this walking eye. Only the camera frame consumes a picture.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Spread {
    /// Number of frames displayed in the current interval.
    pub pictures: u32,
    /// Frames to use for the newest turn.
    pub expected: u32,
    /// Completed intervals, with long delays capped.
    pub recent: [u32; 4],
    /// Index of the next interval in the ring.
    pub at: u32,
    /// Yaw and pitch still withheld from the displayed camera.
    pub left: [f64; 2],
    /// Slices left for each axis.
    pub parts: [u32; 2],
    /// The current interval contains a turn or a remainder.
    pub active: c_int,
    /// The previous interval had a turn, so an earlier eye clock must not rewind it.
    pub was_active: c_int,
}

impl Spread {
    /// Start a new walking path with no pending turn or frame history.
    pub const ZERO: Self = Self {
        pictures: 0,
        expected: 0,
        recent: [0; 4],
        at: 0,
        left: [0.0; 2],
        parts: [0; 2],
        active: 0,
        was_active: 0,
    };
}

/// One slot's walk, model and display (fpred_slot), C's field order.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Slot {
    /// A sample is there.
    pub have: c_int,
    /// v is there.
    pub have_v: c_int,
    /// v_prev is there.
    pub have_v_prev: c_int,
    /// dp and w are there.
    pub have_motion: c_int,
    /// Walking on the floor (grad applies).
    pub slope: c_int,
    /// The sample's tick.
    pub tick: u64,
    /// The model's epoch (a reset or lag switch starts a new one).
    pub epoch: u64,
    /// The walk's anchor (compared only).
    pub anchor: Address,
    /// The room (compared only).
    pub room: Address,
    /// The camera in its room.
    pub pose: Pose,
    /// The room's up square to the camera's right.
    pub up: [f64; 3],
    /// The velocity.
    pub v: [f64; 3],
    /// The velocity of the step before.
    pub v_prev: [f64; 3],
    /// The step's motion: place.
    pub dp: [f64; 3],
    /// The step's motion: turn.
    pub w: [f64; 3],
    /// The step's yaw.
    pub dpsi: f64,
    /// The floor's gradient along the walk.
    pub grad: [f64; 3],
    /// The vertical speed drawn at s (in the air, a lift).
    pub v_un: f64,
    /// The bank is there.
    pub bank_valid: c_int,
    /// The bank's tick.
    pub bank_tick: u64,
    /// The walking bank.
    pub bank: Bank,
    /// The bank after each applied record.
    pub hist_bank: [Bank; HIST],
    /// The input after each applied record.
    pub hist: [Input; HIST],
    /// Their ticks.
    pub hist_tick: [u64; HIST],
    /// The mouse fits per axis and lag.
    pub mouse: [[Fit; LAGS]; 2],
    /// The key rate fits per axis.
    pub rate: [Fit; 2],
    /// The mouse gains.
    pub gain: [f64; 2],
    /// The key rates' acceleration envelope.
    pub rate_acc: [f64; 2],
    /// The last step's rates.
    pub rate_last: [f64; 2],
    /// rate_last is there.
    pub rate_last_valid: c_int,
    /// The lag.
    pub lag: u32,
    /// A turn key's rate per unit at each tick of a press from rest.
    pub turn_on: [[f64; RESP]; 2],
    /// Its samples.
    pub turn_on_n: [[f64; RESP]; 2],
    /// After the release, how much is gone.
    pub turn_off: [[f64; RESP]; 2],
    /// Its samples.
    pub turn_off_n: [[f64; RESP]; 2],
    /// The rates at the release.
    pub rel_rate: [f64; 2],
    /// The guard's ticks left.
    pub guard: u32,
    /// The last check's place error.
    pub now_m: f64,
    /// The last check's angle error.
    pub now_rad: f64,
    /// The horizontal speeds seen.
    pub seen: [f64; SEEN],
    /// Their ticks.
    pub seen_at: [u64; SEEN],
    /// The tick of the last guard.
    pub guard_at: u64,
    /// The walls met.
    pub walls: [Wall; WALLS],
    /// The tick of the last wall.
    pub wall_at: u64,
    /// Aboard a small place (a cockpit).
    pub small: c_int,
    /// Stuck at the last step.
    pub stuck: c_int,
    /// want is there.
    pub have_want: c_int,
    /// X4's smoothed wanted velocity.
    pub want: [f64; 3],
    /// Checks not yet counted (by tick).
    pub pend: [Pending; PEND],
    /// The speed model's log speeds.
    pub theta: [f64; FEATURES],
    /// The speed model's covariance (C's P).
    pub covariance: [f64; FEATURES * FEATURES],
    /// The walk's and strafe's signs seen.
    pub sign: [f64; 2],
    /// The largest pitch seen.
    pub pitch_max: f64,
    /// Samples per feature.
    pub used: [u32; FEATURES],
    /// The place's errors.
    pub err_p: ErrorMean,
    /// The angle's errors.
    pub err_a: ErrorMean,
    /// The place model is ready.
    pub ready_p: c_int,
    /// The angle model is ready.
    pub ready_a: c_int,
    /// The checks due.
    pub checks: [Check; CHECKS],
    /// The path is there.
    pub path_valid: c_int,
    /// The path's place is the model's.
    pub path_model_p: c_int,
    /// The path's angle is the model's.
    pub path_model_a: c_int,
    /// path_dp and path_w are there.
    pub path_motion: c_int,
    /// The path's step.
    pub path_tick: u64,
    /// The path's epoch.
    pub path_epoch: u64,
    /// The path's ticks.
    pub path_n: u32,
    /// The horizon.
    pub h: u32,
    /// The path.
    pub path: [Pose; HORIZON_MAX + 1],
    /// The turn at the path's end and the mouse since the step.
    pub live: c_int,
    /// The lead (ticks).
    pub lead: f64,
    /// The place correction.
    pub cp: [f64; 3],
    /// The angle correction.
    pub cr: [f64; 3],
    /// The display clock at the path's step.
    pub s0_time: f64,
    /// The step's motion at the path's step: place.
    pub path_dp: [f64; 3],
    /// The step's motion at the path's step: turn.
    pub path_w: [f64; 3],
    /// The up at the path's step.
    pub path_up: [f64; 3],
    /// The vertical speed at the path's step.
    pub path_v_un: f64,
    /// The local render remainder, separate from the simulation path and correction.
    pub spread: Spread,
}

impl Slot {
    /// All zero (C's memset).
    pub const ZERO: Self = Self {
        have: 0,
        have_v: 0,
        have_v_prev: 0,
        have_motion: 0,
        slope: 0,
        tick: 0,
        epoch: 0,
        anchor: Address::NULL,
        room: Address::NULL,
        pose: Pose::ZERO,
        up: [0.0; 3],
        v: [0.0; 3],
        v_prev: [0.0; 3],
        dp: [0.0; 3],
        w: [0.0; 3],
        dpsi: 0.0,
        grad: [0.0; 3],
        v_un: 0.0,
        bank_valid: 0,
        bank_tick: 0,
        bank: Bank::ZERO,
        hist_bank: [Bank::ZERO; HIST],
        hist: [Input::ZERO; HIST],
        hist_tick: [0; HIST],
        mouse: [[Fit::ZERO; LAGS]; 2],
        rate: [Fit::ZERO; 2],
        gain: [0.0; 2],
        rate_acc: [0.0; 2],
        rate_last: [0.0; 2],
        rate_last_valid: 0,
        lag: 0,
        turn_on: [[0.0; RESP]; 2],
        turn_on_n: [[0.0; RESP]; 2],
        turn_off: [[0.0; RESP]; 2],
        turn_off_n: [[0.0; RESP]; 2],
        rel_rate: [0.0; 2],
        guard: 0,
        now_m: 0.0,
        now_rad: 0.0,
        seen: [0.0; SEEN],
        seen_at: [0; SEEN],
        guard_at: 0,
        walls: [Wall::ZERO; WALLS],
        wall_at: 0,
        small: 0,
        stuck: 0,
        have_want: 0,
        want: [0.0; 3],
        pend: [Pending::ZERO; PEND],
        theta: [0.0; FEATURES],
        covariance: [0.0; FEATURES * FEATURES],
        sign: [0.0; 2],
        pitch_max: 0.0,
        used: [0; FEATURES],
        err_p: ErrorMean::ZERO,
        err_a: ErrorMean::ZERO,
        ready_p: 0,
        ready_a: 0,
        checks: [Check::ZERO; CHECKS],
        path_valid: 0,
        path_model_p: 0,
        path_model_a: 0,
        path_motion: 0,
        path_tick: 0,
        path_epoch: 0,
        path_n: 0,
        h: 0,
        path: [Pose::ZERO; HORIZON_MAX + 1],
        live: 0,
        lead: 0.0,
        cp: [0.0; 3],
        cr: [0.0; 3],
        s0_time: 0.0,
        path_dp: [0.0; 3],
        path_w: [0.0; 3],
        path_up: [0.0; 3],
        path_v_un: 0.0,
        spread: Spread::ZERO,
    };
}
