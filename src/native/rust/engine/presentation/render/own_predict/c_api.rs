//! What the C unit sees of own predict while its kept C parts (c_kept.h) and its neighbours still read it
//! (tools/dev/rust_shell.py): the fitted models' functions and the feel rules; the rest of the state and the other
//! parts stay C for now (c_shared.h, c_kept.h). Neighbour constants: pilot_predict's two noise floors.
use core::ffi::{c_char, c_int, c_uint};

use x4::CText;
use x4::c::*;

use super::rates_compute::Ticks;
use super::state::STATE;
use super::types::{
    AXES, AXIS_DIM, AxisModel, BETTER, CHANNELS, CMD_DIM, CURSOR, CommandModel, ENVELOPE_DECAY,
    ENVELOPE_GROWTH, ENVELOPE_MARGIN, FAST, FEATURES, HORIZON_MAX, LAMBDA, MODE_OBSERVE, MODE_OFF,
    MODE_PRESENT, MODE_SWAP, OUTLIER, P_TRACE, P0, RANGES, RATE_P0, RATE_STEADY, RATE_STILL, READY, REFUSING,
    RateModel, SATURATED, SLOW, STATES, TAU_MAX_MS, UNEXPLAINED,
};
use super::{
    axes_compute, channels_find, command_compute, lua_export, rates_compute, rules_set, squares_compute,
};

/// pilot_predict's linear noise floor, m/s (PREDICT_LINEAR_NOISE; compared with C at start).
pub const LINEAR_NOISE: f64 = 0.5;
/// pilot_predict's angular noise floor, rad/s (PREDICT_ANGULAR_NOISE; compared with C at start).
pub const ANGULAR_NOISE: f64 = 1e-3;

/// C's `const double v[N]` argument as an array (C reads it: NULL faults there, here the expect).
fn array<'a, const N: usize>(at: *const f64, name: &str) -> &'a [f64; N] {
    refer(at.cast::<[f64; N]>()).expect(name)
}

/// C's `double v[N]` out or in/out argument as an array (NULL: the expect, where C faults).
fn array_mut<'a, const N: usize>(at: *mut f64, name: &str) -> &'a mut [f64; N] {
    slice_mut(at.cast::<[f64; N]>(), 1).first_mut().expect(name)
}

/// C's model pointer as a reference (NULL: the expect, where C faults).
fn model<'a, T>(at: *const T, name: &str) -> &'a T {
    refer(at).expect(name)
}

/// C's model pointer as a mutable reference (NULL: the expect, where C faults).
fn model_mut<'a, T>(at: *mut T, name: &str) -> &'a mut T {
    slice_mut(at, 1).first_mut().expect(name)
}

/// opred_rls_gain's C arguments: P (n x n), x (n), k (n) as slices, then the gain.
fn rls_gain_c(p: *mut f64, n: c_uint, x: *const f64, k: *mut f64) -> c_int {
    let n = n as usize;
    assert!(!p.is_null() && !x.is_null() && !k.is_null(), "opred_rls_gain");
    flag(squares_compute::gain(slice_mut(p, n * n), n, refer_slice(x, n), slice_mut(k, n)))
}

x4::c_api! {
    module "presentation/render/own_predict" prefix x4opred;
    state {
        opred_stop_rule: c_int = STATE.stop_rule;
        opred_turns_rule: c_int = STATE.turns_rule;
        opred_zones_rule: c_int = STATE.zones_rule;
        opred_smooth_rule: c_int = STATE.smooth_rule;
    }
    functions {
        fn opred_index(list: *const u16, count: c_uint, id: c_uint) -> c_int =
            channels_find::index(refer_slice(list, count as usize), id);
        fn opred_rls_init(p: *mut f64, n: c_uint) = {
            assert!(!p.is_null(), "opred_rls_init P");
            squares_compute::init(slice_mut(p, n as usize * n as usize), n as usize)
        };
        fn opred_rls_gain(p: *mut f64, n: c_uint, x: *const f64, k: *mut f64) -> c_int = rls_gain_c(p, n, x, k);
        fn opred_dot(a: *const f64, b: *const f64, n: c_uint) -> f64 =
            squares_compute::dot(refer_slice(a, n as usize), refer_slice(b, n as usize), n as usize);
        fn opred_command_reset(m: *mut CommandModel) = command_compute::reset(model_mut(m, "opred_command_reset m"));
        fn opred_command_ready(m: *const CommandModel, c: c_uint) -> c_int =
            flag(command_compute::ready(model(m, "opred_command_ready m"), c as usize));
        fn opred_command_learn(m: *mut CommandModel, u_prev: *const f64, phi: *const f64, u_now: *const f64) =
            command_compute::learn(
                model_mut(m, "opred_command_learn m"),
                array(u_prev, "u_prev"),
                array(phi, "phi"),
                array(u_now, "u_now"),
            );
        fn opred_command_step(m: *const CommandModel, u_prev: *const f64, phi: *const f64, u: *mut f64) =
            command_compute::step(model(m, "opred_command_step m"), array(u_prev, "u_prev"), array(phi, "phi"),
                array_mut(u, "u"));
        fn opred_noise(axis: c_uint) -> f64 = axes_compute::noise(axis);
        fn opred_axis_reset(a: *mut AxisModel) = axes_compute::reset(model_mut(a, "opred_axis_reset a"));
        fn opred_axis_ready(a: *const AxisModel) -> c_int = flag(axes_compute::ready(model(a, "opred_axis_ready a")));
        fn opred_axis_predict(a: *const AxisModel, v: f64, u: *const f64) -> f64 =
            axes_compute::predict(model(a, "opred_axis_predict a"), v, array(u, "u"));
        fn opred_axis_learn(a: *mut AxisModel, axis: c_uint, v_prev: f64, u_prev: *const f64, u: *const f64,
                            v_now: f64) =
            axes_compute::learn(model_mut(a, "opred_axis_learn a"), axis, v_prev, array(u_prev, "u_prev"),
                array(u, "u"), v_now);
        fn opred_axes_step(axes: *const AxisModel, model_on: c_int, v: *mut f64, u: *const f64, nonfinite: *mut u64) =
            axes_compute::axes_step(
                refer(axes.cast::<[AxisModel; AXES]>()).expect("opred_axes_step axes"),
                model_on != 0,
                array_mut(v, "v"),
                array(u, "u"),
                slice_mut(nonfinite, 1).first_mut(),
            );
        fn opred_feel(stop: c_int, turns: c_int, zones: c_int, smooth: c_int) -> c_int =
            flag(rules_set::feel(stop, turns, zones, smooth));
        fn opred_rate_reset(r: *mut RateModel) = rates_compute::reset(model_mut(r, "opred_rate_reset r"));
        fn opred_rate_target(r: *const RateModel, u: *const f64) -> f64 =
            rates_compute::target(model(r, "opred_rate_target r"), array(u, "u"));
        fn opred_rate_ready(r: *const RateModel) -> c_int = flag(rates_compute::ready(model(r, "opred_rate_ready r")));
        fn opred_rate_use(r: *const RateModel) -> c_int = flag(rates_compute::usable(model(r, "opred_rate_use r")));
        fn opred_rate_step(r: *const RateModel, v: f64, dv: *mut f64, u: *const f64) -> f64 =
            rates_compute::step(model(r, "opred_rate_step r"), v, model_mut(dv, "opred_rate_step dv"), array(u, "u"));
        fn opred_rate_learn(r: *mut RateModel, axis: c_uint, v2: f64, v1: f64, v0: f64, u2: *const f64,
                            u1: *const f64, u0: *const f64) =
            rates_compute::learn(model_mut(r, "opred_rate_learn r"), axis, &Ticks {
                v2,
                v1,
                v0,
                u2: array(u2, "u2"),
                u1: array(u1, "u1"),
                u0: array(u0, "u0"),
            });
    }
    lua {
        lua_own_predict = lua_export::own_predict;
        lua_own_predict_feel = lua_export::own_predict_feel;
        lua_own_predict_frame = lua_export::own_predict_frame;
        lua_own_predict_status = lua_export::own_predict_status;
        lua_own_predict_hud_arm = lua_export::own_predict_hud_arm;
        lua_own_predict_hud = lua_export::own_predict_hud;
        lua_own_predict_hud_open = lua_export::own_predict_hud_open;
        lua_own_predict_hud_status = lua_export::own_predict_hud_status;
    }
    imports {
        fn armed() -> c_int = "opred_armed";
        fn accept_ui() -> c_int = "accept_ui()";
        fn stats_active() -> c_int = "stats.active";
        fn boot_phase() -> c_int = "boot_phase";
        fn arm_joined(kind: c_int, others: c_int, tau_ms: c_uint, cap: c_uint, why: &mut CText) -> c_int =
            "opred_arm_joined(kind, others, tau_ms, cap, why)";
        fn frame(tick: u64, why: &mut CText) -> c_int = "opred_frame(tick, why)";
        fn row_into(out: *mut c_char, capacity: usize) -> c_int = "opred_row(out, capacity)";
        fn status_into(out: *mut c_char, capacity: usize) -> c_int = "opred_status(out, capacity)";
        fn srow_done(name: CText, out: *mut c_char, capacity: usize, n: c_int) -> c_int =
            "srow_done(name, out, capacity, n)";
        fn hud_arm() -> c_int = "ophud_arm()";
        fn hud_why() -> CText = "ophud_why";
        fn hud_enter_as(force: c_int) -> c_int = "ophud_enter_as(force)";
        fn hud_open() -> c_int = "ophud_open";
        fn hud_leave() = "ophud_leave()";
        fn hud_unbalanced_count() = "(void)++ophud_unbalanced";
        fn hud_status(out: *mut c_char, capacity: usize) -> c_int = "ophud_status(out, capacity)";
    }
    constants {
        OPRED_OFF = MODE_OFF;
        OPRED_OBSERVE = MODE_OBSERVE;
        OPRED_PRESENT = MODE_PRESENT;
        OPRED_SWAP = MODE_SWAP;
        OPRED_HORIZON_MAX = HORIZON_MAX;
        OPRED_TAU_MAX_MS = TAU_MAX_MS;
        OPRED_CURSOR = CURSOR;
        OPRED_RANGES = RANGES;
        OPRED_STATES = STATES;
        OPRED_FEATURES = FEATURES;
        OPRED_CHANNELS = CHANNELS;
        OPRED_CMD_DIM = CMD_DIM;
        OPRED_AXES = AXES;
        OPRED_AXIS_DIM = AXIS_DIM;
        OPRED_READY = READY;
        OPRED_BETTER = BETTER;
        OPRED_SLOW = SLOW;
        OPRED_FAST = FAST;
        OPRED_LAMBDA = LAMBDA;
        OPRED_P0 = P0;
        OPRED_P_TRACE = P_TRACE;
        OPRED_OUTLIER = OUTLIER;
        OPRED_UNEXPLAINED = UNEXPLAINED;
        OPRED_REFUSING = REFUSING;
        OPRED_ENVELOPE_DECAY = ENVELOPE_DECAY;
        OPRED_ENVELOPE_MARGIN = ENVELOPE_MARGIN;
        OPRED_ENVELOPE_GROWTH = ENVELOPE_GROWTH;
        OPRED_SATURATED = SATURATED;
        OPRED_RATE_STEADY = RATE_STEADY;
        OPRED_RATE_STILL = RATE_STILL;
        OPRED_RATE_P0 = RATE_P0;
        PREDICT_LINEAR_NOISE = LINEAR_NOISE;
        PREDICT_ANGULAR_NOISE = ANGULAR_NOISE;
    }
    layouts {
        type opred_command = CommandModel { w: w, P: p, err_model: err_model, err_hold: err_hold, lo: lo, hi: hi,
                                            samples: samples, seen: seen };
        type opred_axis = AxisModel { w: w, P: p, err_model: err_model, err_hold: err_hold, err_fast: err_fast,
                                      envelope: envelope, refusing: refusing, samples: samples, refused: refused,
                                      saturated: saturated };
        type opred_rate = RateModel { G: g, PG: pg, w: w, Pw: pw, envelope: envelope, err: err, steady: steady,
                                      fitted: fitted, checks: checks, used: used, ap: ap, ap_err: ap_err,
                                      ap_checks: ap_checks };
    }
    c_includes {
        // Kept C parts: the records, the rate paths, smoothing, steps, presenting, control and the rows (no core
        // feature missing: they follow as Rust parts).
        "presentation/render/own_predict/c_kept.h";
    }
}
