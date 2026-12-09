//! The pass of T at the joiner's admission, in four steps on the main thread with the MoveWorker parked (C's
//! jpass_admit, jpass_wait_ready), and the admission's dispatch (C's jadmit_dispatch).
use x4::data::{pathing_manager, player_controller, universe_id, universe_id_map};
use x4::sync::X4Lock;
use x4::{Address, CText, image, net, os, thread};

use super::c_api::{
    PASS_REGION, PASS_SYNC, PASS_TIMEOUT_MS, PASS_TRAFFIC, issued_tick, main_thread, mass_traffic_active,
    mass_traffic_join, own_controller, pass_mode, pass_ready, pass_rng_point, pass_stride, pass_task,
    pass_timeout_ms, pilot_armed, pilot_slot_count, rc_pose_latch, region_camera_armed_groups,
    region_camera_frame_body, region_camera_installed, region_camera_installed_groups,
    region_camera_join_install, resolve_slot, set_travel_joined, travel_read_installed, travel_read_swap,
    travel_snapshot_active, travel_snapshot_take, view_frame_latch, view_installed, view_lock,
    view_lock_ready, worker_parked,
};
use super::kicks_apply::{kick_region, kick_traffic};
use super::state::STATE;

/// join_admit_passes as the joiner armed it: the extra admission write (join_pctl's), then the pass of T when armed.
pub fn dispatch(t: u64) -> bool {
    if let Some(extra) = STATE.extra.get() {
        extra();
    }
    !STATE.armed.is_set() || admit(t)
}

/// The four steps; false refuses the admission (why names the step).
pub fn admit(t: u64) -> bool {
    let t0 = os::performance_counter();
    let frequency = os::performance_frequency();
    if !STATE.armed.is_set() || STATE.done.is_set() {
        return fail(c"not_armed");
    }
    if t == 0 || issued_tick() != t || os::thread_id() != main_thread() {
        return fail(c"guard");
    }
    let synced = mass_traffic_active() != 0
        && (pass_mode(PASS_TRAFFIC) == PASS_SYNC || pass_mode(PASS_REGION) == PASS_SYNC);
    if synced && !seed_loading_passes(t) {
        return false;
    }
    STATE.steps.bump();
    if !latch_view_data(t) {
        return false;
    }
    STATE.steps.bump();
    if !take_travel_snapshot() {
        return false;
    }
    STATE.steps.bump();
    if synced {
        // Kicked on the pass stride's ticks only; the poses first, as the MoveWorker copies them before its kicks.
        if pass_stride() <= 1 || t.is_multiple_of(u64::from(pass_stride())) {
            rc_pose_latch(0, 0);
            kick_traffic();
            kick_region();
        }
        if mass_traffic_join(t, PASS_TIMEOUT_MS) == 0 {
            return fail(c"join");
        }
    }
    STATE.steps.bump();
    let t1 = os::performance_counter();
    STATE.wait_us.set(if frequency != 0 {
        (t1.wrapping_sub(t0).wrapping_mul(1_000_000) / frequency) as u64
    } else {
        0
    });
    STATE.done.set(true);
    STATE.why.set(CText::of(c"done"));
    true
}

/// Step 1: the loading frame's passes waited out, then seeded for the pass of T with key(T-1).
fn seed_loading_passes(t: u64) -> bool {
    let started = net::tick_count_ms();
    while worker_parked() == 0 {
        if net::tick_count_ms().wrapping_sub(started) >= u64::from(PASS_TIMEOUT_MS) {
            return fail(c"worker");
        }
        thread::sleep(1);
    }
    if !wait_ready(PASS_TRAFFIC) || !wait_ready(PASS_REGION) {
        return fail(c"loading_pass");
    }
    let unseeded =
        |pass| pass_mode(pass) == PASS_SYNC && !pass_task(pass).is_null() && pass_rng_point(pass, t - 1) == 0;
    if unseeded(PASS_TRAFFIC) || unseeded(PASS_REGION) {
        return fail(c"seed");
    }
    true
}

/// Step 2, data only (the latch at T+1 then finds the view points unchanged, as the session's does): the slot
/// ships resolved, the view points latched without a refresh, the stand-ins written, the pending sites installed.
fn latch_view_data(t: u64) -> bool {
    if pilot_armed() != 0 && pilot_slot_count() != 0 {
        let controller = own_controller();
        let object = if controller.is_null() {
            Address::NULL
        } else {
            controller
                .offset(player_controller::proposed::CONTROLLED.offset)
                .read::<Address>()
                .unwrap_or(Address::NULL)
        };
        let map = image::load_global(&universe_id::global::MAP);
        let mut i = 0;
        while i < pilot_slot_count() {
            resolve_slot(i, universe_id_map::function::FIND.entry(), map, object);
            i += 1;
        }
    }
    if view_installed() != 0 && view_lock_ready() != 0 {
        let ok = X4Lock::at(view_lock()).with(|| view_frame_latch(t, 0));
        if ok == 0 {
            return fail(c"view_latch");
        }
    }
    if region_camera_installed() != 0 {
        if region_camera_frame_body(t, 0) == 0 {
            return fail(c"stand_in");
        }
        if region_camera_join_install(t) == 0
            || (region_camera_armed_groups() & !region_camera_installed_groups()) != 0
        {
            return fail(c"rc_install");
        }
    }
    true
}

/// Step 3, the pathing thread idle: the travel snapshot taken and its read moved to the copy.
fn take_travel_snapshot() -> bool {
    if travel_snapshot_active() != 0 && travel_read_installed() == 0 {
        let manager = image::load_global(&pathing_manager::global::INSTANCE);
        if travel_snapshot_take(manager) == 0 {
            return fail(c"travel_snapshot");
        }
        if travel_read_swap() == 0 {
            return fail(c"travel_read");
        }
        set_travel_joined();
    }
    true
}

/// A synced pass's ready byte set (its last pass done), bounded by the pass's timeout.
fn wait_ready(pass: i32) -> bool {
    let task = pass_task(pass);
    if pass_mode(pass) != PASS_SYNC || task.is_null() {
        return true;
    }
    let started = net::tick_count_ms();
    while pass_ready(pass, task) == 0 {
        if net::tick_count_ms().wrapping_sub(started) >= u64::from(pass_timeout_ms(pass)) {
            return false;
        }
        thread::sleep(1);
    }
    true
}

/// Names the step that failed; false.
fn fail(why: &'static core::ffi::CStr) -> bool {
    STATE.why.set(CText::of(why));
    false
}
