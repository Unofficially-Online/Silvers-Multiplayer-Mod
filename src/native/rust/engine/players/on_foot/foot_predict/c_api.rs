//! What the C unit sees of foot predict while C code still reads it (tools/dev/rust_shell.py), and the module's
//! calls into its C neighbours (render_display, pilot_predict, own_predict, pilot_foot, the gate).
use x4::c::*;
use x4::{Address, CText};

use super::state::{ARMED, RawTest, STATE};
use super::types::Spread;
use super::types::{
    Bank, Check, EVENTS_MAX, ErrorMean, Event, Fit, Input, Mode, PILOT_SLOTS, Pose, Record, Slot, StepRow,
    reset,
};
use super::{lua_export, spread_draw, types};
use super::{model_compute, mouse_read, path_compute, poses_compute, predict_arm, status_write, steps_latch};

/// pilot_stock's PSTK_ACTION: an input action event.
pub const STOCK_ACTION: u8 = 0;
/// pilot_stock's PSTK_STATE: an input state event.
pub const STOCK_STATE: u8 = 1;
/// pilot_stock's PSTK_RANGE: an input range event (float bits).
pub const STOCK_RANGE: u8 = 2;
/// pilot_stock's PSTK_SPACE: an input space event.
pub const STOCK_SPACE: u8 = 3;
/// render_display's RDISP_CHAIN_MAX: the view bank's most entries.
pub const CHAIN_MAX: u32 = 24;

/// C's 7 text bytes when the text is there and 7 long (fpred_mode_of compares exactly those).
fn text7<'a>(text: *const c_char, length: usize) -> Option<&'a [u8]> {
    if text.is_null() || length != 7 { None } else { Some(refer_slice(text.cast::<u8>(), 7)) }
}

/// The caller's pose to write (C writes it: NULL ends the process).
fn pose_out<'a>(out: *mut Pose) -> &'a mut Pose {
    slice_mut(out, 1).first_mut().expect("out")
}

/// fpred_row_text: 0 with `out` untouched when the cursor has no row yet, else the row and the next cursor.
fn row_text_c(seq: u64, out: *mut c_char, capacity: usize, next: *mut u64) -> c_int {
    let Some(seq) = status_write::row_seq_shown(seq) else { return 0 };
    let next = slice_mut(next, 1).first_mut().expect("next");
    row(out, capacity, |row| status_write::row_text(row, seq, next))
}

/// fpred_pose: this frame's prediction into `out` (NULL with a prediction ends the process, as C's store).
fn pose_c(out: *mut Pose) -> c_int {
    if !STATE.frame_valid.is_set() {
        return 0;
    }
    flag(steps_latch::pose(pose_out(out)))
}

/// A test's raw mouse reader, called with the module's own buffers.
pub fn raw_test_call(
    test: extern "C" fn(*mut c_int, *mut f32) -> c_int,
    c: &mut [i32; 2],
    sens: &mut [f32; 2],
) -> c_int {
    test(c.as_mut_ptr(), sens.as_mut_ptr())
}

/// render_display's rdisp_motion_of: the motion from a to b (place dp, turn w).
pub fn motion_of(a: &Pose, b: &Pose, dp: &mut [f64; 3], w: &mut [f64; 3]) {
    c_motion_of(a, b, dp.as_mut_ptr(), w.as_mut_ptr());
}

/// render_display's rdisp_advance: b advanced by s along the motion (dp, w).
pub fn advance(b: &Pose, dp: &[f64; 3], w: &[f64; 3], s: f64, out: &mut Pose) {
    c_advance(b, dp.as_ptr(), w.as_ptr(), s, out);
}

/// render_display's rdisp_norm3.
pub fn norm3(v: &[f64; 3]) -> f64 {
    c_norm3(v.as_ptr())
}

/// pilot_predict's predict_mul: out = a b.
pub fn mul(a: &[f64; 9], b: &[f64; 9], out: &mut [f64; 9]) {
    c_mul(a.as_ptr(), b.as_ptr(), out.as_mut_ptr());
}

/// pilot_predict's predict_mul with b and out the same matrix (C's `predict_mul(e, r, r)`).
pub fn mul_into_b(a: &[f64; 9], b_out: &mut [f64; 9]) {
    let b = b_out.as_mut_ptr();
    c_mul(a.as_ptr(), b.cast_const(), b);
}

/// pilot_predict's predict_mul_transposed: out = a b^T.
pub fn mul_transposed(a: &[f64; 9], b: &[f64; 9], out: &mut [f64; 9]) {
    c_mul_transposed(a.as_ptr(), b.as_ptr(), out.as_mut_ptr());
}

/// pilot_predict's predict_log: the rotation vector of a rotation.
pub fn log_map(e: &[f64; 9], w: &mut [f64; 3]) {
    c_log(e.as_ptr(), w.as_mut_ptr());
}

/// pilot_predict's predict_exp: the rotation of a rotation vector.
pub fn exp_map(w: &[f64; 3], e: &mut [f64; 9]) {
    c_exp(w.as_ptr(), e.as_mut_ptr());
}

/// pilot_predict's predict_orthonormalize, in place.
pub fn orthonormalize(r: &mut [f64; 9]) {
    c_orthonormalize(r.as_mut_ptr());
}

/// pilot_predict's predict_angle: the angle between two rotations.
pub fn angle(a: &[f64; 9], b: &[f64; 9]) -> f64 {
    c_angle(a.as_ptr(), b.as_ptr())
}

/// fpred_eval for C: what a frame shows of slot `p` into `out`.
fn eval_c(p: *const Slot, s_cam: f64, s_time: f64, out: *mut Pose) {
    let shown = path_compute::eval(refer(p).expect("p"), s_cam, s_time);
    *pose_out(out) = shown;
}

/// fpred_distance for C.
fn distance_c(a: *const f64, b: *const f64) -> f64 {
    let a: &[f64; 3] = refer_slice(a, 3).try_into().expect("a");
    let b: &[f64; 3] = refer_slice(b, 3).try_into().expect("b");
    poses_compute::distance(a, b)
}

x4::c_api! {
    module "players/on_foot/foot_predict" prefix x4fpred;
    state {
        fpred_mode: c_int = STATE.mode;
        fpred_rows_on: c_int = STATE.rows_on;
        fpred_stage: CText = STATE.stage;
        fpred_slots: [Slot; 9] = STATE.slots;
        fpred_resets: [u64; 4] = STATE.resets;
        fpred_frames: u64 = STATE.frames;
        fpred_drawn: u64 = STATE.drawn;
        fpred_snaps: u64 = STATE.snaps;
        fpred_lag_switches: u64 = STATE.lag_switches;
        fpred_checked: u64 = STATE.checked;
        fpred_corr_n: u64 = STATE.corr_n;
        fpred_eased: u64 = STATE.eased;
        fpred_guards: [u64; 3] = STATE.guards;
        fpred_walls_met: u64 = STATE.walls_met;
        fpred_corr_m_sum: f64 = STATE.corr_m_sum;
        fpred_corr_rad_sum: f64 = STATE.corr_rad_sum;
        fpred_frame_valid: c_int = STATE.frame_valid;
        fpred_frame_pose: Pose = STATE.frame_pose;
        fpred_last_valid: c_int = STATE.last_valid;
        fpred_last_shown: Pose = STATE.last_shown;
        fpred_raw: [c_int; 2] = STATE.raw;
        fpred_raw_yes: [f64; 2] = STATE.raw_yes;
        fpred_live_now: c_int = STATE.live_now;
        fpred_raw_scale_on: c_int = STATE.scale_on;
        fpred_raw_fit: [Fit; 2] = STATE.raw_fit;
        fpred_step_n: u64 = STATE.step_n;
        fpred_step_cp_m: f64 = STATE.step_cp_m;
        fpred_step_cr_rad: f64 = STATE.step_cr_rad;
        fpred_lat_open: c_int = STATE.lat_open;
        fpred_lat_n: [u64; 2] = STATE.lat_n;
        fpred_lat_ms: [f64; 2] = STATE.lat_ms;
        fpred_lat_ticks: [f64; 2] = STATE.lat_ticks;
        fpred_row_seq: u64 = STATE.row_seq;
        fpred_live_frames: u64 = STATE.live_frames;
        fpred_raw_test: Option<extern "C" fn(*mut c_int, *mut f32) -> c_int> = STATE.raw_test;
    }
    hubs {
        fpred_armed: c_int = ARMED;
    }
    functions {
        fn fpred_mode_of(text: *const c_char, length: usize) -> c_int = predict_arm::mode_of(text7(text, length)).value();
        fn fpred_arm(mode: c_int, started: c_int) -> c_int = flag(predict_arm::arm(Mode(mode), is(started)));
        fn fpred_rows_arm(started: c_int) -> c_int = predict_arm::rows_arm(is(started));
        fn fpred_restore() = predict_arm::restore();
        fn fpred_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_write::status);
        fn fpred_row_text(seq: u64, out: *mut c_char, capacity: usize, next: *mut u64) -> c_int =
            row_text_c(seq, out, capacity, next);
        fn fpred_sample(anchor: Address, room: Address, m2: *const Pose, landed: c_int, air: c_int) =
            steps_latch::sample(anchor, room, refer(m2), is(landed), air);
        fn pflook_begin(s: *mut Spread, turn: *const f64) =
            spread_draw::begin(slice_mut(s, 1).first_mut().expect("spread"), refer(turn.cast::<[f64; 2]>()).expect("turn"));
        fn pflook_picture(s: *mut Spread) =
            spread_draw::picture(slice_mut(s, 1).first_mut().expect("spread"));
        fn fpred_frame(s_cam: f64, s_time: f64) = steps_latch::frame(s_cam, s_time);
        fn fpred_leads() -> c_int = flag(steps_latch::leads());
        fn fpred_pose(out: *mut Pose) -> c_int = pose_c(out);
        fn fpred_eval(p: *const Slot, s_cam: f64, s_time: f64, out: *mut Pose) = eval_c(p, s_cam, s_time, out);
        fn fpred_fit_add(f: *mut Fit, x: f64, y: f64) =
            model_compute::fit_add(slice_mut(f, 1).first_mut().expect("fit"), x, y);
        fn fpred_fit_unexplained(f: *const Fit) -> f64 =
            model_compute::fit_unexplained(refer(f).expect("fit"));
        fn fpred_raw_scale(axis: c_uint) -> f64 = mouse_read::raw_scale(axis as usize);
        fn fpred_raw_k(axis: c_uint) -> f64 = mouse_read::raw_k(axis as usize);
        fn fpred_fit_gain(f: *const Fit) -> f64 = model_compute::fit_gain(refer(f).expect("f"));
        fn fpred_mouse_gain(p: *const Slot, axis: c_uint) -> f64 =
            model_compute::mouse_gain(refer(p).expect("p"), axis as usize);
        fn fpred_response() -> f64 = model_compute::response();
        fn fpred_raw_sign(axis: c_uint) -> c_int = mouse_read::raw_sign(axis as usize);
        fn fpred_distance(a: *const f64, b: *const f64) -> f64 = distance_c(a, b);
    }
    lua {
        lua_foot_predict = lua_export::foot_predict;
        lua_foot_predict_rows = lua_export::foot_predict_rows;
        lua_foot_predict_status = lua_export::foot_predict_status;
        lua_foot_predict_row = lua_export::foot_predict_row;
    }
    imports {
        fn tick_dt() -> f64 = "gate_tick_dt()";
        fn issued() -> u64 = "stats.issued";
        fn look_now() -> c_int = "pflook_now()";
        fn spread_on() -> c_int = "pflook.spread_on";
        fn spread_early() = "(void)InterlockedIncrement64(&pflook.early)";
        fn spread_late() = "(void)InterlockedIncrement64(&pflook.late)";
        fn spread_carried() = "(void)InterlockedIncrement64(&pflook.carried)";
        fn spread_picture() = "(void)InterlockedIncrement64(&pflook.pictures)";
        fn look_pending(out: *mut f64) -> c_int = "pflook_pending(out)";
        fn pilot_delay() -> c_uint = "pilot_delay";
        fn capture_slot() -> c_uint = "pstk_capture_slot";
        fn used() -> c_int = "used";
        fn accept_ui() -> c_int = "accept_ui()";
        fn camera_mode() -> c_int = "rdisp_camera_mode";
        fn walk_shift() -> f64 = "fpred_shift";
        fn walk_unshift() = "(void)(fpred_shift = 0)";
        fn walk_restore() = "wsm_restore()";
        fn s_camera() -> f64 = "rdisp_s_camera";
        fn s_time() -> f64 = "rdisp_s_time";
        fn record_applied(slot: c_uint, t: u64, r: &mut Record) -> c_int = "opred_record_applied(slot, t, r)";
        fn record_pending(slot: c_uint, own: c_int, t: u64, r: &mut Record) -> c_int =
            "opred_record_pending(slot, own, t, r)";
        fn c_motion_of(a: &Pose, b: &Pose, dp: *mut f64, w: *mut f64) = "rdisp_motion_of(a, b, dp, w)";
        fn c_advance(b: &Pose, dp: *const f64, w: *const f64, s: f64, out: &mut Pose) =
            "rdisp_advance(b, dp, w, s, out)";
        fn c_norm3(v: *const f64) -> f64 = "rdisp_norm3(v)";
        fn cam_count() -> u64 = "rdisp_cam.count";
        fn cam_entry_key(i: c_uint) -> Address = "rdisp_entry_key(rdisp_cam.bytes, i)";
        fn image() -> Address = "image";
        fn sample_read_u64(key: Address, out: &mut u64) -> c_int = "sample_read(key, out, 8)";
        fn reach_of(vt: u32) -> f64 = "rdisp_reach_of(vt)";
        fn c_mul(a: *const f64, b: *const f64, out: *mut f64) = "predict_mul(a, b, out)";
        fn c_mul_transposed(a: *const f64, b: *const f64, out: *mut f64) = "predict_mul_transposed(a, b, out)";
        fn c_log(e: *const f64, w: *mut f64) = "predict_log(e, w)";
        fn c_exp(w: *const f64, e: *mut f64) = "predict_exp(w, e)";
        fn c_orthonormalize(r: *mut f64) = "predict_orthonormalize(r)";
        fn c_angle(a: *const f64, b: *const f64) -> f64 = "predict_angle(a, b)";
        fn input() -> Address = "pfoot_input()";
        fn sensitivity(input: Address, range: c_int, value: &mut f32) -> c_int = "pfoot_sensitivity(input, range, value)";
        fn qpc() -> i64 = "rf_qpc()";
        fn freq() -> i64 = "rf_freq()";
    }
    constants {
        PILOT_SLOTS = types::PILOT_SLOTS;
        PSTK_EVENTS_MAX = types::EVENTS_MAX;
        PSTK_ACTION = self::STOCK_ACTION;
        PSTK_STATE = self::STOCK_STATE;
        PSTK_RANGE = self::STOCK_RANGE;
        PSTK_SPACE = self::STOCK_SPACE;
        RDISP_CHAIN_MAX = self::CHAIN_MAX;
        FPRED_OFF = Mode::OFF.value();
        FPRED_PRESENT = Mode::PRESENT.value();
        FPRED_OBSERVE = Mode::OBSERVE.value();
        FPRED_RESET_ROOM = reset::ROOM;
        FPRED_RESET_GAP = reset::GAP;
        FPRED_RESET_STEP = reset::STEP;
        FPRED_RESET_WALK = reset::WALK;
        FPRED_RESETS = reset::RESETS;
        FPRED_KEYS = types::key::KEYS;
        FPRED_HORIZON_MAX = types::HORIZON_MAX;
        FPRED_HIST = types::HIST;
        FPRED_CHECKS = types::CHECKS;
        FPRED_LAGS = types::LAGS;
        FPRED_RESP = types::RESP;
        FPRED_WALLS = types::WALLS;
        FPRED_SEEN = types::SEEN;
        FPRED_PEND = types::PEND;
        FPRED_ROWS = types::ROWS;
        FPRED_FEATURES = types::FEATURES;
        FPRED_GUARD_TICKS = types::GUARD_TICKS;
        FPRED_STUCK_TICKS = types::STUCK_TICKS;
        FPRED_COMMIT = types::COMMIT;
        FPRED_STEADY = types::STEADY;
        FPRED_LAT_TICKS = types::LAT_TICKS;
        FPRED_RAW_MIN = types::RAW_MIN;
    }
    layouts {
        type rdisp_xf = Pose { r: r, t: t };
        type pstk_event = Event { kind: kind, id: id, value: value };
        type pstk_record = Record { flags: flags, capture16: capture16, cursor: cursor, aim: aim, steer: steer,
            view: view, fov: fov, target: target, count: count, events: events, pick: pick, pick_point: pick_point,
            pick_vector: pick_vector, pick_distance: pick_distance, has_ledger: has_ledger, ledger: ledger };
        type fpred_bank = Bank { key: key, run: run, tapped: tapped, axis: axis, mouse: mouse, tap: tap };
        type fpred_in = Input { fwd: fwd, strafe: strafe, turn: turn, look: look, mouse: mouse, run: run, slow: slow,
            crouch: crouch, analog: analog };
        type fpred_fit = Fit { sxx: sxx, sxy: sxy, syy: syy, n: n, moved: moved };
        type fpred_check = Check { due: due, epoch: epoch, model: model, hold: hold };
        type fpred_err = ErrorMean { n: n, model: model, hold: hold };
        type fpred_row = StepRow { seq: seq, tick: tick, lag: lag, h: h, got: got, ready: ready, keys: keys,
            guard: guard, lead: lead, speed: speed, corr_m: corr_m, corr_rad: corr_rad, err_m: err_m,
            err_rad: err_rad, now_m: now_m, now_rad: now_rad, yaw_rate: yaw_rate };
        type pflook_spread = Spread { pictures: pictures, expected: expected, recent: recent, at: at,
            left: left, parts: parts, active: active, was_active: was_active };
        type fpred_slot = Slot { have: have, have_v: have_v, have_v_prev: have_v_prev, have_motion: have_motion,
            slope: slope, tick: tick, epoch: epoch, anchor: anchor, room: room, pose: pose, up: up, v: v,
            v_prev: v_prev, dp: dp, w: w, dpsi: dpsi, grad: grad, v_un: v_un, bank_valid: bank_valid,
            bank_tick: bank_tick, bank: bank, hist_bank: hist_bank, hist: hist, hist_tick: hist_tick, mouse: mouse,
            rate: rate, gain: gain, rate_acc: rate_acc, rate_last: rate_last, rate_last_valid: rate_last_valid,
            lag: lag, turn_on: turn_on, turn_on_n: turn_on_n, turn_off: turn_off, turn_off_n: turn_off_n,
            rel_rate: rel_rate, guard: guard, now_m: now_m, now_rad: now_rad, seen: seen, seen_at: seen_at,
            guard_at: guard_at, walls: walls, wall_at: wall_at, small: small, stuck: stuck, have_want: have_want,
            want: want, pend: pend, theta: theta, P: covariance, sign: sign, pitch_max: pitch_max, used: used,
            err_p: err_p, err_a: err_a, ready_p: ready_p, ready_a: ready_a, checks: checks, path_valid: path_valid,
            path_model_p: path_model_p, path_model_a: path_model_a, path_motion: path_motion, path_tick: path_tick,
            path_epoch: path_epoch, path_n: path_n, h: h, path: path, live: live, lead: lead, cp: cp, cr: cr,
            s0_time: s0_time, path_dp: path_dp, path_w: path_w, path_up: path_up, path_v_un: path_v_un, spread: spread };
    }
}

/// The slots' count as C declares fpred_slots (PILOT_SLOTS + 1).
const _: () = assert!(PILOT_SLOTS + 1 == 9 && EVENTS_MAX == 31);
/// The raw test's state type is the one c_api spells.
const _: fn(RawTest) = |_| {};
