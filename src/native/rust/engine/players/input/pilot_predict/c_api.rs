//! What the C unit sees of pilot predict (tools/dev/rust_shell.py): the state under its C names (slot 10's kept C,
//! hit_native, adaptive, own_predict and the tests read it); the pose math, the model, the display smoothing, the
//! records on the wire, the sampling, the frame, arm and the rows under their C names; the Lua methods;
//! pilot_inputs' slots and records, the gate's counters and step length, and the kept C part's pins and slot 10
//! counts it reads.
use core::ffi::{c_char, c_int, c_uint};

use x4::c::*;
use x4::data::{agent, camera, component, component_view_cache, universe};
use x4::{Address, CText, Row};

use super::state::STATE;
use super::types::{
    ANGULAR_NOISE, AXES, BUCKETS, Entry, GAIN_ALPHA, HORIZON_MAX, LINEAR_NOISE, LOCAL_RING, MIN_SAMPLES,
    MODE_ASSIST, Model, OVERSHOOT, Offset, PRESENT_ANGLE, PRESENT_POSITION, Pose, RECORD_BYTES, RING, RISE,
    Record, SATURATED, SETTLE, SLOTS, SNAP_ANGLE, SNAP_POSITION, SOURCE_SCRIPT, SOURCE_WIRE, Slot, Stat,
    TAU_MAX_MS, VIEW_POSITION, VIEW_ROTATION, kind, mode,
};
use super::{
    camera_count, display_smooth, limits_set, lua_export, model_fit, model_run, pending_parse, pose_measure,
    prediction_arm, rotation_compose, slot_compute, status_write, targets_future, view_read, view_verify,
};

/// pilot_inputs' PILOT_SLOTS under its C name (the state's array length).
pub const PILOT_SLOTS: usize = SLOTS;

/// Slot 10's counts (present_state.h, kept C) as the status row reads them.
pub struct PresentCounts {
    /// Slot 10 calls.
    pub calls: u64,
    /// Displayed poses written.
    pub applied: u64,
    /// Blocks put back.
    pub restored: u64,
    /// Blocks the engine wrote meanwhile.
    pub foreign: u64,
    /// Calls without this tick's hand-over.
    pub stale: u64,
    /// Calls whose block was not the verified one.
    pub refused: u64,
    /// Failures (each stops the gate).
    pub failures: i64,
}

/// Slot 10's counts now.
pub fn present_counts() -> PresentCounts {
    PresentCounts {
        calls: present_calls(),
        applied: present_applied(),
        restored: present_restored(),
        foreign: present_foreign(),
        stale: present_stale(),
        refused: present_refused(),
        failures: present_failures(),
    }
}

/// pilot_inputs' pilot_limits_valid(limits): flight limits a record can be scaled by.
pub fn limits_valid(limits: &[f32; 8]) -> bool {
    is(limits_valid_c(limits.as_ptr()))
}

/// The render RNG split is installed (render_rng_installed && render_rng_mode == RENDER_RNG_SPLIT).
pub fn render_split() -> bool {
    is(render_split_c())
}

/// The present mode's pins hold (predict_pins, kept C: checked once).
pub fn pins() -> bool {
    is(pins_c())
}

/// Slot `index`'s (0-based) applied record as hex into `rest` (pilot_encode + pilot_hex: 2 * RECORD_BYTES digits
/// and a 0); the digits written.
pub fn record_hex(index: c_uint, rest: &mut [u8]) -> c_int {
    let digits = 2 * RECORD_BYTES;
    assert!(rest.len() > digits, "record_hex: no room");
    record_hex_c(index, rest.as_mut_ptr().cast::<c_char>());
    digits as c_int
}

/// predict_view_block as C calls it: the outs written only when it answers 1 (C's callers read them only then).
fn view_block_c(object: *mut u8, block: *mut *mut u8, other: *mut *mut u8, parent: *mut u64) -> c_int {
    match view_read::block(Address::new(object as usize)) {
        Some(view) => {
            *place(block) = view.block.as_c();
            *place(other) = view.other.as_c();
            *place(parent) = view.parent;
            1
        }
        None => 0,
    }
}

/// A C array or record handed in, by value (NULL faults, as C's read through it).
fn take<T: Copy>(pointer: *const T) -> T {
    *refer(pointer).expect("NULL where C reads")
}

/// A C array of doubles handed in, its first N by value.
fn doubles<const N: usize>(pointer: *const f64) -> [f64; N] {
    take(pointer.cast::<[f64; N]>())
}

/// A C record or array written through, as a Rust reference for the call (NULL faults, as C's write).
fn place<'a, T>(pointer: *mut T) -> &'a mut T {
    slice_mut(pointer, 1).first_mut().expect("NULL where C writes")
}

/// A C array of doubles written through: its first N.
fn doubles_out<'a, const N: usize>(pointer: *mut f64) -> &'a mut [f64; N] {
    place(pointer.cast::<[f64; N]>())
}

/// predict_mul / predict_mul_transposed / predict_log / predict_exp as C calls them: inputs read first, so the
/// output may be one of them (C's `predict_mul(e, r, r)`).
fn matrix_op<const A: usize, const B: usize>(
    input: *const f64,
    out: *mut f64,
    op: impl FnOnce(&[f64; A]) -> [f64; B],
) {
    let value = op(&doubles::<A>(input));
    *doubles_out::<B>(out) = value;
}

/// pilot_inputs' pilot_target(r, limits, group, axis, NULL): one raw Steering target of a record.
pub fn target(r: &Record, limits: &[f32; 8], group: u32, axis: u32) -> f32 {
    pilot_target_c(r, limits.as_ptr(), group, axis)
}

/// pilot_inputs' pilot_script(slot, t, start, r): the script's record of slot (1..N) at tick t.
pub fn script(slot: u32, t: u64, start: u64, r: &mut Record) {
    pilot_script_c(slot, t, start, r);
}

/// pilot_inputs' pilot_pending(text, sizeof text): the records on the wire as text; false when they do not fit.
pub fn pending(text: &mut [u8]) -> bool {
    is(pilot_pending_c(text.as_mut_ptr().cast::<c_char>(), text.len()))
}

/// pilot_inputs' pilot_unhex(hex, length, bytes): a NUL-terminated hex text as a record's bytes.
pub fn unhex(hex: &[u8; 2 * RECORD_BYTES + 1], length: usize) -> Option<[u8; RECORD_BYTES]> {
    let mut bytes = [0u8; RECORD_BYTES];
    is(pilot_unhex_c(hex.as_ptr().cast::<c_char>(), length, bytes.as_mut_ptr())).then_some(bytes)
}

/// pilot_inputs' pilot_decode(bytes, &r): a record's bytes as a record.
pub fn decode(bytes: &[u8; RECORD_BYTES]) -> Option<Record> {
    let mut r = Record::default();
    is(pilot_decode_c(bytes.as_ptr(), &mut r)).then_some(r)
}

/// predict_run as C calls it: steps targets from raw, the end rates only when out_rates is not NULL.
fn run_c(
    m: *const Model,
    base: *const Pose,
    rates: *const f64,
    raw: *const [f64; 6],
    steps: c_uint,
    out: *mut Pose,
    out_rates: *mut f64,
) {
    let model = take(m);
    let raw = slice(raw, steps as usize);
    let (pose, v) = model_run::run(&model, &take(base), &doubles::<AXES>(rates), raw);
    *place(out) = pose;
    if !out_rates.is_null() {
        *doubles_out::<AXES>(out_rates) = v;
    }
}

/// predict_future as C calls it: h steps' targets into raw, applied NULL for an undriven slot.
fn future_c(
    slot: c_uint,
    tick: u64,
    h: c_uint,
    limits: *const f32,
    applied: *const Record,
    raw: *mut [f64; 6],
) -> c_uint {
    let limits = take(limits.cast::<[f32; 8]>());
    let raw = slice_mut(raw, h as usize);
    targets_future::future(slot, tick, &limits, refer(applied), raw)
}

x4::c_api! {
    module "players/input/pilot_predict" prefix x4ppred;
    state {
        predict_slots: [Slot; PILOT_SLOTS] = STATE.slots;
        predict_mode: c_int = STATE.mode;
        predict_armed: c_int = STATE.armed;
        predict_horizon: c_uint = STATE.horizon;
        predict_tau_ms: c_uint = STATE.tau_ms;
        predict_frames: u64 = STATE.frames;
        predict_last_tick: u64 = STATE.last_tick;
        predict_raw_rows: u64 = STATE.raw_rows;
        predict_failures: Volatile<i64> = STATE.failures;
        predict_stage: CText = STATE.stage;
        predict_camera_samples: u64 = STATE.camera.samples;
        predict_camera_cached: u64 = STATE.camera.cached;
        predict_camera_on_ship: u64 = STATE.camera.on_ship;
        predict_camera_unreadable: u64 = STATE.camera.unreadable;
    }
    functions {
        fn predict_dot3(a: *const f64, b: *const f64) -> f64 =
            rotation_compose::dot3(&doubles::<3>(a), &doubles::<3>(b));
        fn predict_mul(a: *const f64, b: *const f64, out: *mut f64) = {
            let b = doubles::<9>(b);
            matrix_op::<9, 9>(a, out, |a| rotation_compose::mul(a, &b));
        };
        fn predict_mul_transposed(a: *const f64, b: *const f64, out: *mut f64) = {
            let b = doubles::<9>(b);
            matrix_op::<9, 9>(a, out, |a| rotation_compose::mul_transposed(a, &b));
        };
        fn predict_log(e: *const f64, w: *mut f64) = matrix_op::<9, 3>(e, w, rotation_compose::log);
        fn predict_exp(w: *const f64, e: *mut f64) = matrix_op::<3, 9>(w, e, rotation_compose::exp);
        fn predict_orthonormalize(r: *mut f64) = rotation_compose::orthonormalize(doubles_out::<9>(r));
        fn predict_angle(a: *const f64, b: *const f64) -> f64 =
            rotation_compose::angle(&doubles::<9>(a), &doubles::<9>(b));
        fn predict_distance(a: *const Pose, b: *const Pose) -> f64 = pose_measure::distance(&take(a), &take(b));
        fn predict_pose_from_bank(bank: *const f32, out: *mut Pose) -> c_int =
            flag(pose_measure::from_bank(&take(bank.cast::<[f32; 16]>()), place(out)));
        fn predict_rates(from: *const Pose, to: *const Pose, dt: f64, v: *mut f64) = {
            let rates = pose_measure::rates(&take(from), &take(to), dt);
            *doubles_out::<AXES>(v) = rates;
        };
        fn predict_advance(pose: *mut Pose, v: *const f64, dt: f64) = {
            let v = doubles::<AXES>(v);
            pose_measure::advance(place(pose), &v, dt);
        };
        fn predict_model_reset(m: *mut Model) = model_fit::reset(place(m));
        fn predict_targets(r: *const Record, limits: *const f32, out: *mut f64) = {
            let raw = model_fit::targets(&take(r), &take(limits.cast::<[f32; 8]>()));
            *doubles_out::<AXES>(out) = raw;
        };
        fn predict_calibrate(m: *mut Model, v_prev: *const f64, v_now: *const f64, raw: *const f64) = {
            let (v_prev, v_now, raw) = (doubles::<AXES>(v_prev), doubles::<AXES>(v_now), doubles::<AXES>(raw));
            model_fit::calibrate(place(m), &v_prev, &v_now, &raw);
        };
        fn predict_axis_ready(m: *const Model, i: c_uint) -> c_int = flag(model_fit::axis_ready(&take(m), i as usize));
        fn predict_step(m: *const Model, v: *mut f64, raw: *const f64) = {
            let (model, raw) = (take(m), doubles::<AXES>(raw));
            model_run::step(&model, doubles_out::<AXES>(v), &raw);
        };
        fn predict_run(m: *const Model, base: *const Pose, rates: *const f64, raw: *const [f64; 6], steps: c_uint,
                       out: *mut Pose, out_rates: *mut f64) = run_c(m, base, rates, raw, steps, out, out_rates);
        fn predict_offset_apply(pose: *const Pose, c: *const Offset, out: *mut Pose) = {
            let shown = display_smooth::offset_apply(&take(pose), &take(c));
            *place(out) = shown;
        };
        fn predict_smooth(c: *mut Offset, continuation: *const Pose, next: *const Pose, lambda: f64) -> c_int = {
            let (continuation, next) = (take(continuation), take(next));
            flag(display_smooth::smooth(place(c), &continuation, &next, lambda))
        };
        fn predict_stat_add(s: *mut Stat, value: f64, edges: *const f64) = {
            let edges = doubles::<{ BUCKETS - 1 }>(edges);
            display_smooth::stat_add(place(s), value, &edges);
        };
        fn predict_pending_parse(text: *const c_char, first: u64, count: c_uint, out: *mut Record,
                                 present: *mut u8) -> c_int =
            flag(pending_parse::parse(cstr(text), first, slice_mut(out, count as usize),
                                      slice_mut(present, count as usize)));
        fn predict_future(slot: c_uint, tick: u64, h: c_uint, limits: *const f32, applied: *const Record,
                          raw: *mut [f64; 6]) -> c_uint = future_c(slot, tick, h, limits, applied, raw);
        fn predict_view_block(object: *mut u8, block: *mut *mut u8, other: *mut *mut u8, parent: *mut u64) -> c_int =
            view_block_c(object, block, other, parent);
        fn predict_view_deviation(block: *const f32, xyz: *const f32, deviation: *mut f64) = {
            let answer = view_verify::deviation(&take(block.cast::<[f32; 16]>()), &take(xyz.cast::<[f32; 12]>()));
            *doubles_out::<2>(deviation) = answer;
        };
        fn predict_floats(pose: *const Pose, out: *mut f32) = {
            let floats = view_verify::floats(&take(pose));
            *place(out.cast::<[f32; 12]>()) = floats;
        };
        fn predict_camera_sample() = camera_count::sample();
        fn predict_arm(mode: c_int, horizon: c_uint, tau_ms: c_uint) -> c_int =
            flag(prediction_arm::arm(mode, horizon, tau_ms));
        fn predict_frame(tick: u64) -> c_int = flag(slot_compute::frame(tick));
        fn predict_rate_switched(from_hz: c_uint, to_hz: c_uint) = limits_set::rate_switched(from_hz, to_hz);
        fn predict_row(out: *mut c_char, capacity: usize) -> c_int = status_write::row(&mut Row::begin_c(out, capacity));
        fn predict_status(out: *mut c_char, capacity: usize) -> c_int =
            status_write::status(&mut Row::begin_c(out, capacity));
        fn predict_raw(slot: c_uint, out: *mut c_char, capacity: usize) -> c_int =
            status_write::raw(slot, &mut Row::begin_c(out, capacity), capacity);
    }
    lua {
        lua_pilot_predict = lua_export::pilot_predict;
        lua_pilot_predict_frame = lua_export::pilot_predict_frame;
        lua_pilot_predict_status = lua_export::pilot_predict_status;
        lua_pilot_predict_raw = lua_export::pilot_predict_raw;
    }
    imports {
        fn tick_dt() -> f64 = "gate_tick_dt()";
        fn pilot_source() -> c_uint = "pilot_source";
        fn pilot_start() -> u64 = "pilot_start";
        fn pilot_stop() -> u64 = "pilot_stop";
        fn pilot_target_c(r: &Record, limits: *const f32, group: c_uint, axis: c_uint) -> f32 =
            "pilot_target(r, limits, group, axis, NULL)";
        fn pilot_script_c(slot: c_uint, t: u64, start: u64, r: &mut Record) = "pilot_script(slot, t, start, r)";
        fn pilot_pending_c(out: *mut c_char, capacity: usize) -> c_int = "pilot_pending(out, capacity)";
        fn pilot_unhex_c(text: *const c_char, length: usize, out: *mut u8) -> c_int = "pilot_unhex(text, length, out)";
        fn pilot_decode_c(bytes: *const u8, r: &mut Record) -> c_int = "pilot_decode(bytes, r)";
        fn slot_count() -> c_uint = "pilot_slot_count";
        fn slot_resolved(index: c_uint) -> c_uint = "pilot_slots[index].resolved";
        fn slot_object(index: c_uint) -> Address = "pilot_slots[index].object";
        fn slot_agent(index: c_uint) -> Address = "pilot_slots[index].agent";
        fn slot_driving(index: c_uint) -> c_uint = "pilot_slots[index].driving";
        fn slot_record(index: c_uint, out: &mut Record) = "(void)(*out = pilot_slots[index].record)";
        fn slot_applied(index: c_uint, k: c_uint) -> i64 =
            "InterlockedCompareExchange64(&pilot_slots[index].applied[k], 0, 0)";
        fn limits_valid_c(limits: *const f32) -> c_int = "pilot_limits_valid(limits)";
        fn record_hex_c(index: c_uint, out: *mut c_char) =
            "({ unsigned char bytes[PILOT_RECORD_BYTES]; pilot_encode(&pilot_slots[index].record, bytes); pilot_hex(bytes, PILOT_RECORD_BYTES, out); })";
        fn pilot_armed() -> c_int = "pilot_armed";
        fn pilot_delay() -> c_uint = "pilot_delay";
        fn pilot_frame_tick() -> u64 = "pilot_frame_tick";
        fn gate_slot() -> c_uint = "stats.slot";
        fn gate_active() -> c_int = "stats.active";
        fn gate_issued() -> u64 = "stats.issued";
        fn accept_ui() -> c_int = "accept_ui()";
        fn boot_phase() -> c_int = "boot_phase";
        fn render_split_c() -> c_int = "(render_rng_installed && render_rng_mode == RENDER_RNG_SPLIT)";
        fn pins_c() -> c_int = "predict_pins()";
        fn present_close() = "(void)(predict_present_open = 0, predict_present_block = NULL)";
        fn present_calls() -> u64 = "predict_present_calls";
        fn present_applied() -> u64 = "predict_present_applied";
        fn present_restored() -> u64 = "predict_present_restored";
        fn present_foreign() -> u64 = "predict_present_foreign";
        fn present_stale() -> u64 = "predict_present_stale";
        fn present_refused() -> u64 = "predict_present_refused";
        fn present_failures() -> i64 = "predict_present_failures";
    }
    constants {
        PREDICT_AXES = AXES;
        PREDICT_HORIZON_MAX = HORIZON_MAX;
        PREDICT_MIN_SAMPLES = MIN_SAMPLES;
        PREDICT_OVERSHOOT = OVERSHOOT;
        PREDICT_LINEAR_NOISE = LINEAR_NOISE;
        PREDICT_ANGULAR_NOISE = ANGULAR_NOISE;
        PREDICT_SNAP_POSITION = SNAP_POSITION;
        PREDICT_SNAP_ANGLE = SNAP_ANGLE;
        PREDICT_SATURATED = SATURATED;
        PREDICT_RISE = RISE;
        PREDICT_SETTLE = SETTLE;
        PREDICT_GAIN_ALPHA = GAIN_ALPHA;
        PREDICT_BUCKETS = BUCKETS;
        PILOT_RECORD_BYTES = RECORD_BYTES;
        PILOT_LOCAL_RING = LOCAL_RING;
        PILOT_SOURCE_SCRIPT = SOURCE_SCRIPT;
        PILOT_MODE_ASSIST = MODE_ASSIST;
        PILOT_SLOTS = PILOT_SLOTS;
        PILOT_SOURCE_WIRE = SOURCE_WIRE;
        PILOT_LIMITS = agent::proposed::FLIGHT_LIMITS;
        PREDICT_RING = RING;
        PREDICT_TAU_MAX_MS = TAU_MAX_MS;
        PREDICT_VIEW_POSITION = VIEW_POSITION;
        PREDICT_VIEW_ROTATION = VIEW_ROTATION;
        PREDICT_PRESENT_POSITION = PRESENT_POSITION;
        PREDICT_PRESENT_ANGLE = PRESENT_ANGLE;
        PREDICT_OFF = mode::OFF;
        PREDICT_OBSERVE = mode::OBSERVE;
        PREDICT_PRESENT = mode::PRESENT;
        PREDICT_MODEL = kind::MODEL;
        PREDICT_DEAD = kind::DEAD;
        PREDICT_NONE = kind::NONE;
        PREDICT_DISPLAY = kind::DISPLAY;
        PREDICT_KINDS = kind::KINDS;
        PREDICT_VIEW_INDEX = component::global::VIEW_CACHE_LATEST_INDEX.rva;
        PREDICT_VIEW_CACHE = component::VIEW_CACHE;
        PREDICT_VIEW_STRIDE = component::VIEW_CACHE_STRIDE;
        PREDICT_VIEW_BLOCK = component_view_cache::proposed::POSE_BLOCK;
        PREDICT_UNIVERSE = universe::global::INSTANCE.rva;
        PREDICT_PLAYER_CAMERA = universe::proposed::PLAYER_CAMERA;
        PREDICT_CAMERA_ATTACHED = camera::ANCHOR;
        PREDICT_CAMERA_BLOCKS = camera::VIEW_BLOCK_CACHE;
    }
    layouts {
        type predict_pose = Pose { p: p, r: r };
        type predict_offset = Offset { p: p, r: r };
        type predict_stat = Stat { n: n, sum: sum, sq: sq, max: max, bucket: bucket };
        type predict_model = Model { gain: gain, up: up, down: down, corr: corr, sign: sign, samples: samples,
                                     refused: refused, flips: flips };
        type pilot_record = Record { mode: mode, buttons: buttons, capture16: capture16, q: q, target: target };
        type predict_entry = Entry { tick: tick, frame: frame, valid: valid, rates_valid: rates_valid, driven: driven,
                                     sim: sim, rates: rates, native: native, predicted: predicted, made: made,
                                     pframe: pframe, made_pose: made_pose };
        type predict_slot = Slot { enabled: enabled, have_end: have_end, applied_known: applied_known, model: model,
                                   ring: ring, correction: correction, end: end, display: display,
                                   end_rates: end_rates, end_tick: end_tick, display_tick: display_tick,
                                   applied_prev: applied_prev, pos: pos, ang: ang, samples: samples,
                                   bad_reads: bad_reads, frame_changes: frame_changes, resets: resets, snaps: snaps,
                                   undriven: undriven, predictions: predictions, missing_records: missing_records,
                                   checked: checked, skipped: skipped, last_pos: last_pos, last_ang: last_ang,
                                   view_ok: view_ok, view_mismatch: view_mismatch, view_shared: view_shared,
                                   view_missing: view_missing, view_parent: view_parent,
                                   present_bounds: present_bounds, view_deviation: view_deviation,
                                   present_ready: present_ready, present_tick: present_tick,
                                   present_sim: present_sim, present_shown: present_shown };
    }
}
