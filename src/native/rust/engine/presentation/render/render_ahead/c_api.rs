//! Shared render_display samples, the C ship table and pilot_predict's matrix operations.
use core::ffi::c_void;

use x4::c::*;
use x4::{Address, Row};

use super::state::STATE;
use super::types::{self, HUD, Item, Matrix, Pose, SHIPS, Ship, Vector};
use super::x4_needs::{self, BLOCK_BYTES};
use super::{arc_compute, hud_apply, motion_compute, poses_compute, session_arm, status_write, steps_apply};

/// Number of pilot slots shared by the player and prediction tables.
pub const PILOT_SLOTS: u32 = 8;
/// Own prediction mode that moves the player's displayed ship.
pub const PRESENT: c_int = 2;
/// Maximum valid horizon in steps.
pub const HORIZON_MAX: u32 = 30;

/// The same C table entry read by render_shots and the display tests.
pub fn ship(index: usize) -> &'static Ship {
    assert!(index < SHIPS);
    refer(ship_ptr(index as c_uint)).expect("rahead_ships")
}

/// Take the generation's base before its count, as in the move worker's sample pass.
pub fn items() -> &'static [Item] {
    refer_slice(items_ptr(), item_count() as usize)
}

/// Address of one persistent UI block in the aligned array.
pub fn block(index: usize) -> Address {
    let table = field_pointer::<[[u8; BLOCK_BYTES]; HUD], _>(&STATE.blocks.0);
    Address::new(table.cast::<[u8; BLOCK_BYTES]>().wrapping_add(index) as usize)
}

/// Sample the entire pointer through the same guarded reader used by render_display.
pub fn sample_pointer(at: Address) -> Option<Address> {
    let mut value = Address::NULL;
    (sample_address(at, &mut value) != 0).then_some(value)
}

/// Test all coordinates using render_display's finite check.
pub fn finite(pose: &[f32; 16]) -> bool {
    finite_c(pose.as_ptr()) != 0
}

/// Transform the display sample into the double-precision parent frame.
pub fn sample_pose(item: &Item) -> Pose {
    let mut out = Pose::default();
    pose_from(item.pose.get().as_ptr(), &mut out);
    out
}

/// Update only the coordinates the display's conversion writes.
pub fn write_pose(pose: &Pose, out: &mut [f32; 16]) {
    pose_to(pose, out.as_mut_ptr());
}

/// Advance by the display frame's offset, using the final motion of the predicted arc.
pub fn frame_pose(ship: &Ship, steps: f64) -> Pose {
    let mut out = Pose::default();
    advance_c(&ship.g.get(), ship.dp.get().as_ptr(), ship.w.get().as_ptr(), steps, &mut out);
    out
}

/// The display module's three-coordinate length.
pub fn norm(v: &Vector) -> f64 {
    norm_c(v.as_ptr())
}

/// The predictor's dot product in its own operation order.
pub fn dot(a: &Vector, b: &Vector) -> f64 {
    dot_c(a.as_ptr(), b.as_ptr())
}

/// Dot product with one of the three rows of a rotation.
pub fn dot_row(a: &Vector, axes: &Matrix, row: usize) -> f64 {
    dot_c(a.as_ptr(), axes[row * 3..].as_ptr())
}

/// The predictor's exponential map of a local turn.
pub fn rotation(turn: &Vector) -> Matrix {
    let mut out = [0.0; 9];
    exp_c(turn.as_ptr(), out.as_mut_ptr());
    out
}

/// Compose the turn with the starting axes.
pub fn multiply(a: &Matrix, b: &Matrix) -> Matrix {
    let mut out = [0.0; 9];
    mul_c(a.as_ptr(), b.as_ptr(), out.as_mut_ptr());
    out
}

/// Apply the residual turn with the second operand also serving as the destination.
pub fn rotate_in_place(a: &Matrix, b: &mut Matrix) {
    let out = b.as_mut_ptr();
    mul_c(a.as_ptr(), out.cast_const(), out);
}

/// Local correction from the new prediction to the previous arc.
pub fn turn_between(continued: &Matrix, next: &Matrix) -> Vector {
    let mut matrix = [0.0; 9];
    let mut turn = [0.0; 3];
    mul_transposed(continued.as_ptr(), next.as_ptr(), matrix.as_mut_ptr());
    log_c(matrix.as_ptr(), turn.as_mut_ptr());
    turn
}

/// C always supplies a full destination when a pose or vector is written.
fn store<T>(out: *mut T, value: T) {
    *slice_mut(out, 1).first_mut().expect("prediction output") = value;
}

/// Advance from the three inputs before writing the final motion and then the pose.
fn arc(x: *const Pose, dp: *const f64, w: *const f64, n: f64, out: *mut Pose, end: *mut f64) {
    let start = *refer(x).expect("x");
    let step = *refer(dp.cast::<Vector>()).expect("dp");
    let turn = *refer(w.cast::<Vector>()).expect("w");
    let (next, last) = arc_compute::advance(start, step, turn, n);
    store(end.cast::<Vector>(), last);
    store(out, next);
}

/// Leave the caller's pose untouched when the place is not current.
fn shown(place: c_uint, s: f64, out: *mut Pose) -> c_int {
    let Some(pose) = poses_compute::shown(place, s) else {
        return 0;
    };
    store(out, pose);
    1
}

/// Preserve pointer identity for shots and the C tests, including NULL on a stale place.
fn at(place: c_uint, id: u64) -> *const Ship {
    poses_compute::at(place, id).map_or(core::ptr::null(), core::ptr::from_ref)
}

x4::c_api! {
    module "presentation/render/render_ahead" prefix x4rahead;
    functions {
        fn rahead_arc(x: *const Pose, dp: *const f64, w: *const f64, n: f64, out: *mut Pose, end: *mut f64) =
            arc(x, dp, w, n, out, end);
        fn rahead_reset() = session_arm::reset();
        fn rahead_pose(a: *const Ship, s: f64, out: *mut Pose) =
            store(out, poses_compute::pose(refer(a).expect("a"), s));
        fn rahead_shown(place: c_uint, s: f64, out: *mut Pose) -> c_int = shown(place, s, out);
        fn rahead_left(s: f64) -> f64 = poses_compute::left(s);
        fn rahead_lead_of(a: *const Ship, s: f64, left: f64, lead: *mut f64) =
            store(lead.cast::<Vector>(), poses_compute::lead(refer(a).expect("a"), s, left));
        fn rahead_at(place: c_uint, id: u64) -> *const Ship = at(place, id);
        fn rahead_one(a: *mut Ship, it: *const Item, want: f64) =
            motion_compute::update(refer(a).expect("a"), refer(it).expect("it"), want);
        fn rahead_step() = steps_apply::step();
        fn rahead_steps_of(object: *const c_void) -> f64 =
            poses_compute::steps_of(Address::new(object as usize));
        fn rahead_hud_enter() = hud_apply::enter();
        fn rahead_hud_leave() = hud_apply::leave();
        fn rahead_arm(on: c_int) -> c_int = flag(session_arm::arm(on));
        fn rahead_restore() = session_arm::restore();
        fn rahead_status(out: *mut c_char, capacity: usize) -> c_int = {
            let mut status = Row::continue_c(out, capacity);
            status_write::status(&mut status);
            status.end()
        };
    }
    imports {
        fn ship_ptr(i: c_uint) -> *mut Ship = "&rahead_ships[i]";
        fn clear_table() = "(void)memset(rahead_ships, 0, sizeof(rahead_ships))";
        fn count() -> c_uint = "rahead_count";
        fn set_count(n: c_uint) = "(void)(rahead_count = n)";
        fn armed() -> c_int = "rahead_armed";
        fn set_armed(value: c_int) = "(void)(rahead_armed = value)";
        fn on() -> c_int = "rahead_on";
        fn set_on(value: c_int) = "(void)(rahead_on = value)";
        fn ramp() -> f64 = "rahead_ramp";
        fn set_ramp(value: f64) = "(void)(rahead_ramp = value)";
        fn snaps() -> u64 = "rahead_snaps";
        fn count_snap() = "(void)++rahead_snaps";
        fn carried() -> u64 = "rahead_carried";
        fn count_carried() = "(void)++rahead_carried";
        fn has_override() -> c_int = "(rahead_test_h != NULL)";
        fn override_steps() -> f64 = "rahead_test_h()";
        fn install_enter() = "(void)(ophud_more_enter = rahead_hud_enter)";
        fn install_leave() = "(void)(ophud_more_leave = rahead_hud_leave)";
        fn owns_enter() -> c_int = "(ophud_more_enter == rahead_hud_enter)";
        fn clear_enter() = "(void)(ophud_more_enter = NULL)";
        fn clear_leave() = "(void)(ophud_more_leave = NULL)";
        fn issued() -> u64 = "stats.issued";
        fn slot() -> c_uint = "stats.slot";
        fn pilot_count() -> c_uint = "pilot_slot_count";
        fn pilot(i: c_uint) -> Address = "pilot_slots[i].object";
        fn target(k: c_uint) -> Address = "paim_slot_target(k)";
        fn prediction_armed() -> c_int = "opred_armed";
        fn prediction_mode() -> c_int = "opred_mode";
        fn enabled(i: c_uint) -> c_int = "opred_slots[i].enabled";
        fn ready(i: c_uint) -> c_int = "opred_slots[i].ready";
        fn effective(i: c_uint) -> f64 = "opred_slots[i].h_eff";
        fn hud_offset() -> f64 = "opred_hud_offset()";
        fn camera_valid() -> c_int = "rdisp_cam.valid";
        fn camera_count() -> u64 = "rdisp_cam.count";
        fn camera_key(i: c_uint) -> Address = "rdisp_entry_key(rdisp_cam.bytes, i)";
        fn picture_extra() -> c_uint = "rf_fps";
        fn picture_table(bank: c_uint, camera: &mut Address, table: &mut Address, entries: &mut Address,
            count: &mut u64, anchor: &mut Address) -> c_int =
            "rdisp_table(bank, camera, table, entries, count, anchor)";
        fn picture_inverse(pose: &Pose, out: &mut Pose) -> c_int = "rdisp_inverse(pose, out)";
        fn picture_compose(a: &Pose, b: &Pose, out: &mut Pose) = "rdisp_compose(a, b, out)";
        fn motion_mode() -> c_int = "rdisp_motion_mode";
        fn generation() -> c_uint = "rdisp_gen";
        fn items_ptr() -> *mut Item = "rdisp_items[rdisp_gen]";
        fn item_count() -> c_uint = "rdisp_item_count[rdisp_gen]";
        fn clear_place(i: c_uint) = "(void)(rdisp_items[rdisp_gen][i].ahead = 0)";
        fn lookup(g: c_uint, object: Address) -> c_int = "rdisp_lookup(g, object)";
        fn zone() -> Address = "rdisp_zone";
        fn vtable(object: Address) -> u32 = "rradar_vt(object)";
        fn live(id: u64) -> Address = "rshot_live(id)";
        fn us(ticks: i64) -> u64 = "rf_us(ticks)";
        fn tick_dt() -> f64 = "PREDICT_DT";
        fn view(object: Address, bank: c_uint) -> Address = "rdisp_vc(object, bank)";
        fn sample_bank(at: Address, value: &mut u32) -> c_int = "sample_read(at, value, 4)";
        fn sample_address(at: Address, value: &mut Address) -> c_int = "sample_read(at, value, 8)";
        fn sample_block(at: Address, out: Address) -> c_int = "sample_read(at, out, RDISP_BLOCK_BYTES)";
        fn finite_c(pose: *const f32) -> c_int = "rdisp_finite(pose)";
        fn pose_from(pose: *const f32, out: &mut Pose) = "rdisp_xf_from(pose, out)";
        fn pose_to(pose: &Pose, out: *mut f32) = "rdisp_xf_to(pose, out)";
        fn advance_c(pose: &Pose, dp: *const f64, w: *const f64, s: f64, out: &mut Pose) =
            "rdisp_advance(pose, dp, w, s, out)";
        fn norm_c(v: *const f64) -> f64 = "rdisp_norm3(v)";
        fn dot_c(a: *const f64, b: *const f64) -> f64 = "predict_dot3(a, b)";
        fn mul_c(a: *const f64, b: *const f64, out: *mut f64) = "predict_mul(a, b, out)";
        fn mul_transposed(a: *const f64, b: *const f64, out: *mut f64) = "predict_mul_transposed(a, b, out)";
        fn log_c(matrix: *const f64, turn: *mut f64) = "predict_log(matrix, turn)";
        fn exp_c(turn: *const f64, matrix: *mut f64) = "predict_exp(turn, matrix)";
    }
    constants {
        RAHEAD_SHIPS = SHIPS;
        RAHEAD_NEAR = types::NEAR;
        RAHEAD_FAR = types::FAR;
        RAHEAD_LEAD = types::LEAD;
        RAHEAD_TAU = types::TAU;
        RAHEAD_SNAP = types::SNAP;
        RAHEAD_SNAP_ANGLE = types::SNAP_ANGLE;
        RAHEAD_RAMP = types::RAMP;
        RAHEAD_REST = types::REST;
        RAHEAD_GRAVES = types::GRAVES;
        RAHEAD_KINDS = types::KINDS;
        RAHEAD_HUD = HUD;
        RDISP_BLOCK_BYTES = BLOCK_BYTES;
        RDISP_VIEW_INDEX = x4_needs::VIEW_INDEX;
        RDISP_VC_BLOCK = x4_needs::BLOCK_OFFSET;
        PILOT_SLOTS = PILOT_SLOTS;
        OPRED_PRESENT = PRESENT;
        OPRED_HORIZON_MAX = HORIZON_MAX;
    }
    layouts {
        type rdisp_xf = Pose { r: r, t: t };
        type rdisp_item = Item { object: object, block: block, parent: parent, id: id, pose: pose,
            dp: dp, w: w, motion: motion, moved: moved, snap: snap, other: other, fresh: fresh,
            ahead: ahead };
        type rahead_ship = Ship { id: id, tick: tick, object: object, parent: parent, h: h, g: g, dp: dp,
            w: w, cp: cp, cr: cr, at: at, step: step, body: body };
    }
}
