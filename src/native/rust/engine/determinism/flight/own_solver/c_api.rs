//! What the C unit sees of the own solver while C code still reads it (tools/dev/rust_shell.py): the state the
//! tests set, the functions near_solver.h, own_predict.h, gate.c and the tests call, the hook X4 calls, and the
//! neighbours' C this module asks for (own_predict, pilot_predict, pilot_slots, view_points, near_solver).
use core::ffi::{c_char, c_int, c_uint, c_void};

use x4::c::{flag, is, refer, refer_slice, row, row_length, slice_mut};
use x4::data::player_controller;
use x4::{Address, CText, OwnTable};

use super::block_read::{CallArgs, copy_moved};
use super::call_latch::{controller, hook, post, posts, solver};
use super::clock_compute::{clock, now_us};
use super::deltas_compute::class_of;
use super::hook_arm::{arm, memory, page_fits};
use super::hook_restore::restore;
use super::lua_export;
use super::path_compute::{Ask, free_path, path};
use super::replay_compute::{autoroll, chain, predict, replay};
use super::site_verify::{overlaps, pins, site_state, unpatch_copy};
use super::state::STATE;
use super::status_write::{
    delta_of, delta_text, dump_of, dump_text, frame, frame_ready, pair_c, status as status_row,
};
use super::step_compute::{bits_equal, step, wanted};
use super::types::{
    BLOCK_BYTES, CHUNK, DELTAS, Delta, FreeStep, HeldStep, Note, PAGE, PART, Pose, RING, SolverState, Stat,
};

/// X4's motion solver's prototype (C's osolv_fn): block, acceleration, local, pose, velocity.
pub type SolveFn = extern "C" fn(*mut c_void, *mut c_void, *mut c_void, *mut c_void, *mut c_void) -> u64;
/// X4's velocity request (C's osolv_request_fn): sub-object, value, axis, epsilon.
pub type RequestFn = extern "C" fn(*mut c_void, f64, c_int, f64);

/// own_predict's channels per step (C's OPRED_CHANNELS; compared with C).
const OPRED_CHANNELS: usize = 7;
/// own_predict's longest horizon (C's OPRED_HORIZON_MAX; compared with C).
const OPRED_HORIZON_MAX: usize = 30;

/// A table's address as C sees it (`T *`).
pub fn table_address<T: x4::mem::Plain, const N: usize>(table: OwnTable<T, N>) -> Address {
    Address::new(table.as_ptr() as usize)
}

/// One private step of X4's solver (or the tests' stand-in) on the work state, with the block and the four
/// arguments where they lie in it. No borrow of the state is held: X4 writes it.
pub fn solve_work(solve: SolveFn, work: OwnTable<SolverState, 1>) -> u64 {
    let base = work.as_ptr().cast::<u8>();
    let at = |offset: usize| base.wrapping_add(offset).cast::<c_void>();
    solve(
        at(0),
        at(core::mem::offset_of!(SolverState, acceleration)),
        at(core::mem::offset_of!(SolverState, local)),
        at(core::mem::offset_of!(SolverState, pose)),
        at(core::mem::offset_of!(SolverState, velocity)),
    )
}

/// X4's velocity request (or the tests' stand-in) on the work block's controller at `controller`.
pub fn request_work(
    request: RequestFn,
    work: OwnTable<SolverState, 1>,
    controller: usize,
    value: f64,
    axis: i32,
    epsilon: f64,
) {
    let sub = work.as_ptr().cast::<u8>().wrapping_add(controller).cast::<c_void>();
    request(sub, value, axis, epsilon);
}

/// The call's displacement swapped by view_points' compare-and-swap of 4 bytes after the call opcode.
pub fn swap_call_rel(expected: [u8; 4], value: [u8; 4]) -> bool {
    is(view_cas_bytes(
        player_controller::site::INTEGRATE_CALL_SOLVE.rva + 1,
        expected.as_ptr(),
        value.as_ptr(),
        4,
    ))
}

/// The image is loaded (C's `image`).
pub fn image_loaded() -> bool {
    !x4::image::base().is_null()
}

/// The image's base (C's `(uintptr_t)image`).
pub fn image_base() -> u64 {
    x4::image::base() as u64
}

/// own_predict's commands of the steps after `from` (the kept C part).
pub fn commands(
    from: u64,
    h: u32,
    u: &mut [[[f64; OPRED_CHANNELS]; OPRED_HORIZON_MAX]; 2],
    ready: &mut [c_int; 2],
) {
    commands_into(from, h, u.as_mut_ptr(), ready.as_mut_ptr());
}

/// own_predict's commands at `from`.
pub fn opred_base_u(from: u64) -> [f64; 7] {
    let mut u = [0.0f64; 7];
    base_u_into(from, u.as_mut_ptr());
    u
}

/// A pose from a block's 16 floats (pilot_predict's predict_pose_from_bank).
pub fn pose_from_bank(bank: &[f32; 16], out: &mut Pose) -> bool {
    is(pose_from_bank_c(bank.as_ptr(), out))
}

/// The distance of two poses (pilot_predict's predict_distance).
pub fn predict_distance(a: &Pose, b: &Pose) -> f64 {
    distance_c(a, b)
}

/// The angle between two rotations (pilot_predict's predict_angle).
pub fn predict_angle(a: &[f64; 9], b: &[f64; 9]) -> f64 {
    angle_c(a.as_ptr(), b.as_ptr())
}

/// A pose moved on by body rates for dt (pilot_predict's predict_advance).
pub fn predict_advance(pose: &mut Pose, v: &[f64; 6], dt: f64) {
    advance_c(pose, v.as_ptr(), dt);
}

/// The body rates from one pose to the next in dt (pilot_predict's predict_rates).
pub fn predict_rates(from: &Pose, to: &Pose, dt: f64, v: &mut [f64; 6]) {
    rates_c(from, to, dt, v.as_mut_ptr());
}

/// The rotation of a rotation vector (pilot_predict's predict_exp).
pub fn predict_exp(w: &[f64; 3], e: &mut [f64; 9]) {
    exp_c(w.as_ptr(), e.as_mut_ptr());
}

/// The product of two rotations (pilot_predict's predict_mul).
pub fn predict_mul(a: &[f64; 9], b: &[f64; 9], out: &mut [f64; 9]) {
    mul_c(a.as_ptr(), b.as_ptr(), out.as_mut_ptr());
}

/// The dot product of the first three lanes (pilot_predict's predict_dot3).
pub fn predict_dot3(a: &[f64], b: &[f64]) -> f64 {
    assert!(a.len() >= 3 && b.len() >= 3, "predict_dot3 reads three lanes");
    dot3_c(a.as_ptr(), b.as_ptr())
}

/// near_solver's part of the frame row, after ours in `out`.
pub fn near_frame(tick: u64, out: &mut [u8]) -> c_int {
    nsolv_frame(tick, out.as_mut_ptr().cast(), out.len())
}

/// near_solver's status fields, after ours in `out`.
pub fn near_status(out: &mut [u8]) -> c_int {
    nsolv_status(out.as_mut_ptr().cast(), out.len())
}

/// near_solver's stage text.
pub fn nsolv_stage() -> CText {
    CText::from_c(nsolv_stage_c())
}

/// The arguments X4 or a C caller passed to a path request, as the Rust path takes them.
#[allow(clippy::too_many_arguments)]
fn path_of(
    tick: u64,
    steps: c_uint,
    u_now: *const f64,
    u: *const [f64; OPRED_CHANNELS],
    at: *const Pose,
    rates: *const f64,
    again: c_int,
    path_out: *mut Pose,
    body: impl FnOnce(&Ask, &mut [Pose]) -> bool,
) -> c_int {
    let u_now = refer(u_now.cast::<[f64; 7]>()).expect("u_now");
    let ask = Ask {
        tick,
        u_now,
        u: refer_slice(u, steps as usize),
        at: refer(at).expect("at"),
        rates: refer(rates.cast::<[f64; 6]>()),
        again: is(again),
    };
    flag(body(&ask, slice_mut(path_out, steps as usize)))
}

/// The hook's arguments as addresses.
fn args_of(
    acceleration: *mut c_void,
    local: *mut c_void,
    pose: *mut c_void,
    velocity: *mut c_void,
) -> CallArgs {
    CallArgs {
        acceleration: Address::new(acceleration as usize),
        local: Address::new(local as usize),
        pose: Address::new(pose as usize),
        velocity: Address::new(velocity as usize),
    }
}

x4::c_api! {
    module "determinism/flight/own_solver" prefix x4osolv;
    state {
        osolv_armed: c_int = STATE.switches.armed;
        osolv_installed: c_int = STATE.switches.installed;
        osolv_failed: c_int = STATE.switches.failed;
        osolv_draws: c_int = STATE.switches.draws;
        osolv_checks: c_int = STATE.switches.checks;
        osolv_off: c_int = STATE.switches.off;
        osolv_page: *mut u8 = STATE.page;
        osolv_stage: *const c_char = STATE.stage;
        osolv_posts: *mut SolverState = STATE.records.posts;
        osolv_pre: *mut SolverState = STATE.records.pre;
        osolv_work: *mut SolverState = STATE.records.work;
        osolv_deltas: *mut Delta = STATE.records.deltas;
        osolv_notes: [Note; 16] = STATE.records.notes;
        osolv_held: [HeldStep; 16] = STATE.records.held;
        osolv_free: [FreeStep; 16] = STATE.records.free;
        osolv_stats: [Stat; 6] = STATE.stats;
        osolv_calls: u64 = STATE.counters.calls;
        osolv_own: u64 = STATE.counters.own;
        osolv_again: u64 = STATE.counters.again;
        osolv_one: u64 = STATE.counters.one;
        osolv_one_exact: u64 = STATE.counters.one_exact;
        osolv_one_words: u64 = STATE.counters.one_words;
        osolv_one_skipped: u64 = STATE.counters.one_skipped;
        osolv_foreigns: u64 = STATE.counters.foreigns;
        osolv_overflows: u64 = STATE.counters.overflows;
        osolv_bad: u64 = STATE.counters.bad;
        osolv_frames: u64 = STATE.counters.frames;
        osolv_drawn: u64 = STATE.counters.drawn;
        osolv_continued: u64 = STATE.counters.continued;
        osolv_laid: u64 = STATE.counters.laid;
        osolv_apart: u64 = STATE.counters.apart;
        osolv_pushes: u64 = STATE.counters.pushes;
        osolv_frees: u64 = STATE.counters.frees;
        osolv_us: [f64; 4] = STATE.timing.us;
        osolv_us_sum: [f64; 4] = STATE.timing.us_sum;
        osolv_us_max: [f64; 4] = STATE.timing.us_max;
        osolv_us_n: u64 = STATE.timing.us_n;
        osolv_draw_us: f64 = STATE.timing.draw_us;
        osolv_draw_sum: f64 = STATE.timing.draw_sum;
        osolv_draw_max: f64 = STATE.timing.draw_max;
        osolv_parent: *mut u8 = STATE.parent;
        osolv_test_fn: Option<extern "C" fn(*mut c_void, *mut c_void, *mut c_void, *mut c_void, *mut c_void) -> u64> =
            STATE.test_solve;
        osolv_test_request: Option<extern "C" fn(*mut c_void, f64, c_int, f64)> = STATE.test_request;
    }
    functions {
        fn osolv_now_us() -> f64 = now_us();
        fn osolv_class(index: c_uint) -> c_uint = class_of(index as usize);
        fn osolv_copy(to: *mut u64, source: *const u64, count: c_uint, from: u64, delta: u64) = {
            let source = refer_slice(source, count as usize);
            copy_moved(slice_mut(to, count as usize), |i| source[i], from, delta);
        };
        fn osolv_clock(s: *mut SolverState) -> c_int = flag(clock(&mut slice_mut(s, 1)[0]));
        fn osolv_step() -> c_int = flag(step());
        fn osolv_wanted(s: *const SolverState, axis: c_uint) -> f64 = wanted(refer(s).expect("osolv_wanted"), axis);
        fn osolv_bits_equal(a: *const f32, b: *const f32) -> c_int = flag(bits_equal(
            refer(a.cast::<[f32; 16]>()).expect("a"),
            refer(b.cast::<[f32; 16]>()).expect("b"),
        ));
        fn osolv_controller() -> Address = controller();
        fn osolv_post(tick: u64) -> *const SolverState = match post(tick) {
            Some(i) => posts().as_ptr().wrapping_add(i).cast_const(),
            None => core::ptr::null(),
        };
        #[hook] fn osolv_hook(
            block: *mut c_void,
            acceleration: *mut c_void,
            local: *mut c_void,
            pose: *mut c_void,
            velocity: *mut c_void,
        ) -> u64 = {
            let original = solver();
            hook(Address::new(block as usize), args_of(acceleration, local, pose, velocity), || {
                original(block, acceleration, local, pose, velocity)
            })
        };
        fn osolv_chain(from: u64, to: u64) -> c_int = flag(chain(from, to));
        fn osolv_replay(from: u64, to: u64, kind: c_int) -> c_int = flag(replay(from, to, kind as usize));
        fn osolv_autoroll(s: *mut SolverState, roll: f64) = autoroll(&mut slice_mut(s, 1)[0], roll);
        fn osolv_predict(
            tick: u64,
            steps: c_uint,
            u_now: *const f64,
            u: *const [f64; OPRED_CHANNELS],
            path_out: *mut Pose,
        ) -> c_int = flag(predict(
            tick,
            steps as usize,
            refer(u_now.cast::<[f64; 7]>()).expect("u_now"),
            refer_slice(u, steps as usize),
            slice_mut(path_out, steps as usize),
        ));
        fn osolv_free_path(
            c: *const u8,
            tick: u64,
            steps: c_uint,
            u_now: *const f64,
            u: *const [f64; OPRED_CHANNELS],
            at: *const Pose,
            rates: *const f64,
            again: c_int,
            path_out: *mut Pose,
        ) -> c_int = path_of(tick, steps, u_now, u, at, rates, again, path_out, |ask, out| {
            free_path(Address::new(c as usize), ask, out)
        });
        fn osolv_path(
            tick: u64,
            steps: c_uint,
            u_now: *const f64,
            u: *const [f64; OPRED_CHANNELS],
            at: *const Pose,
            rates: *const f64,
            again: c_int,
            path_out: *mut Pose,
        ) -> c_int = path_of(tick, steps, u_now, u, at, rates, again, path_out, path);
        fn osolv_pair(out: *mut c_char, capacity: usize, name: *const c_char, have: c_int, p: f64, a: f64) -> c_int =
            pair_c(
                slice_mut(out.cast::<u8>(), capacity),
                CText::from_c(name),
                is(have),
                p,
                a,
            );
        fn osolv_frame(tick: u64, out: *mut c_char, capacity: usize) -> c_int =
            if frame_ready(tick) { row(out, capacity, |r| frame(tick, r)) } else { 0 };
        fn osolv_delta_text(tick: u64, out: *mut c_char, capacity: usize) -> c_int = match delta_of(tick) {
            Some(d) => row(out, capacity, |r| delta_text(tick, d, r)),
            None => 0,
        };
        fn osolv_dump_text(part: c_uint, out: *mut c_char, capacity: usize) -> c_int = match dump_of(part, capacity) {
            Some(state) => row_length(out, capacity, |r| dump_text(part, state, r)),
            None => 0,
        };
        fn osolv_status(out: *mut c_char, capacity: usize) -> c_int = row(out, capacity, status_row);
        fn osolv_pins() -> c_int = flag(pins());
        fn osolv_site() -> c_int = site_state();
        fn osolv_memory() -> c_int = flag(memory());
        fn osolv_alloc_page() -> *mut u8 = x4::patch::alloc_near(
            x4::image::p(player_controller::site::INTEGRATE_CALL_SOLVE.rva),
            PAGE,
            |page| page_fits(page as usize),
        );
        fn osolv_arm(draws: c_int, checks: c_int) -> c_int = flag(arm(is(draws), is(checks)));
        fn osolv_restore() = restore();
        fn osolv_overlaps(source: *const c_void, bytes: usize) -> c_int = flag(overlaps(source as usize, bytes));
        fn osolv_unpatch_copy(source: *const c_void, copy: *mut c_void, bytes: usize) = if overlaps(source as usize, bytes) {
            unpatch_copy(source as usize, slice_mut(copy.cast::<u8>(), bytes));
        };
    }
    lua {
        lua_own_solver = lua_export::own_solver;
        lua_own_solver_near = lua_export::own_solver_near;
        lua_own_solver_draw = lua_export::own_solver_draw;
        lua_own_solver_frame = lua_export::own_solver_frame;
        lua_own_solver_delta = lua_export::own_solver_delta;
        lua_own_solver_dump = lua_export::own_solver_dump;
        lua_own_solver_status = lua_export::own_solver_status;
    }
    imports {
        fn stats_active() -> c_int = "stats.active";
        fn stats_issued() -> u64 = "stats.issued";
        fn stats_slot() -> c_uint = "stats.slot";
        fn ui_thread() -> u32 = "ui_thread";
        fn boot_phase() -> c_int = "boot_phase";
        fn accept_ui() -> c_int = "accept_ui()";
        fn join_catching_up() -> c_int = "join_catching_up()";
        fn pilot_slots() -> c_uint = "PILOT_SLOTS";
        fn pnat_controller() -> Address = "pnat_controller";
        fn pslot_seated(k: c_uint) -> c_int = "pslots[k].seated";
        fn pslot_controller(k: c_uint) -> Address = "pslots[k].controller";
        fn pslot_assist(k: c_uint) -> c_int = "pslots[k].assist[0]";
        fn pnat_assist_of(c: Address) -> c_int = "pnat_assist_of(c)";
        fn gate_tick_dt_at(t: u64) -> f64 = "gate_tick_dt_at(t)";
        fn predict_dt() -> f64 = "PREDICT_DT";
        fn opred_armed() -> c_int = "opred_armed";
        fn opred_last_tick() -> u64 = "opred_last_tick";
        fn opred_horizon() -> c_uint = "opred_horizon";
        fn opred_horizon_max() -> c_uint = "OPRED_HORIZON_MAX";
        fn opred_solver_switches() -> u64 = "opred_solver_switches";
        fn opred_checked_now() -> c_uint = "opred_slots[stats.slot - 1].checked_now";
        fn opred_old_pos() -> f64 = "opred_slots[stats.slot - 1].old_pos";
        fn opred_old_ang() -> f64 = "opred_slots[stats.slot - 1].old_ang";
        fn opred_last_shown_pos() -> f64 = "opred_slots[stats.slot - 1].last_shown_pos";
        fn opred_last_shown_ang() -> f64 = "opred_slots[stats.slot - 1].last_shown_ang";
        fn opred_parent() -> Address = "opred_slots[stats.slot - 1].parent";
        fn opred_raw_valid() -> c_uint = "opred_slots[stats.slot - 1].raw_valid";
        fn opred_raw_flight() -> c_uint = "opred_slots[stats.slot - 1].raw_flight";
        fn opred_raw_autopilot() -> c_uint = "opred_slots[stats.slot - 1].raw_autopilot";
        fn opred_solver_tick() -> u64 = "opred_slots[stats.slot - 1].solver_tick";
        fn opred_correction_p() -> f64 = "sqrt(predict_dot3(opred_slots[stats.slot - 1].correction.p, opred_slots[stats.slot - 1].correction.p))";
        fn opred_correction_r() -> f64 = "sqrt(predict_dot3(opred_slots[stats.slot - 1].correction.r, opred_slots[stats.slot - 1].correction.r))";
        fn opred_held_latch(i: c_uint) -> c_int = "(osolv_held[i].held = opred_slots[stats.slot - 1].held, 0)";
        fn opred_base_ok(from: u64) -> c_int = "(opred_slots[stats.slot - 1].ring[from % OPRED_RING].tick == from && opred_slots[stats.slot - 1].ring[from % OPRED_RING].u_valid)";
        fn base_u_into(from: u64, u: *mut f64) -> c_int = "(memcpy(u, opred_slots[stats.slot - 1].ring[from % OPRED_RING].u, sizeof(double) * OPRED_CHANNELS), 0)";
        fn commands_into(from: u64, h: c_uint, u: *mut [[f64; OPRED_CHANNELS]; OPRED_HORIZON_MAX], ready: *mut c_int) -> c_int = "(osolv_commands(&opred_slots[stats.slot - 1], &opred_slots[stats.slot - 1].ring[from % OPRED_RING], from, h, u, ready), 0)";
        fn opred_path_set(on: c_int) -> c_int = "(opred_solver_path = on ? osolv_path : NULL, 0)";
        fn opred_path_clear() -> c_int = "(opred_solver_path == osolv_path ? (opred_solver_path = NULL, 0) : 0)";
        fn pose_from_bank_c(bank: *const f32, out: *mut Pose) -> c_int = "predict_pose_from_bank(bank, out)";
        fn distance_c(a: *const Pose, b: *const Pose) -> f64 = "predict_distance(a, b)";
        fn angle_c(a: *const f64, b: *const f64) -> f64 = "predict_angle(a, b)";
        fn advance_c(pose: *mut Pose, v: *const f64, dt: f64) -> c_int = "(predict_advance(pose, v, dt), 0)";
        fn rates_c(from: *const Pose, to: *const Pose, dt: f64, v: *mut f64) -> c_int = "(predict_rates(from, to, dt, v), 0)";
        fn exp_c(w: *const f64, e: *mut f64) -> c_int = "(predict_exp(w, e), 0)";
        fn mul_c(a: *const f64, b: *const f64, out: *mut f64) -> c_int = "(predict_mul(a, b, out), 0)";
        fn dot3_c(a: *const f64, b: *const f64) -> f64 = "predict_dot3(a, b)";
        fn view_cas_bytes(rva: c_uint, expected: *const u8, value: *const u8, n: c_uint) -> c_int = "view_cas_bytes(rva, expected, value, n)";
        fn nsolv_ships() -> c_uint = "NSOLV_SHIPS";
        fn nsolv_arm(n: c_uint) -> c_int = "nsolv_arm(n)";
        fn nsolv_stage_c() -> *const c_char = "nsolv_stage";
        fn nsolv_installed() -> c_int = "nsolv_installed";
        fn nsolv_frame(tick: u64, out: *mut c_char, capacity: usize) -> c_int = "nsolv_frame(tick, out, capacity)";
        fn nsolv_status(out: *mut c_char, capacity: usize) -> c_int = "nsolv_status(out, capacity)";
    }
    constants {
        OSOLV_BYTES = BLOCK_BYTES;
        OSOLV_RING = RING;
        OSOLV_DELTAS = DELTAS;
        OSOLV_CHUNK = CHUNK;
        OSOLV_PART = PART;
        OSOLV_AT = player_controller::MOTION_SOLVER;
        OPRED_CHANNELS = OPRED_CHANNELS;
        OPRED_HORIZON_MAX = OPRED_HORIZON_MAX;
    }
    layouts {
        type osolv_state = SolverState { words: words, acceleration: acceleration, local: local, pose: pose, velocity: velocity };
        type osolv_delta = Delta {
            tick: tick, valid: valid, count: count, overflow: overflow, foreign: foreign, foreign_p: foreign_p,
            foreign_v: foreign_v, foreign_w: foreign_w, pose: pose, velocity: velocity, index: index, value: value
        };
        type osolv_note = Note { tick: tick, valid: valid, block: block };
        type osolv_stat = Stat { n: n, exact: exact, sum_p: sum_p, sum_a: sum_a, max_p: max_p, max_a: max_a };
        type osolv_held_step = HeldStep { tick: tick, held: held };
        type osolv_free_step = FreeStep { tick: tick, w: w };
        type predict_pose = Pose { p: p, r: r };
    }
    c_includes {
        "determinism/flight/own_solver/c_kept.h";
    }
}
