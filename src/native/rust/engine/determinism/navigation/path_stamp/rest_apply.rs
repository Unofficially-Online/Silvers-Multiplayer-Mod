//! Step three: X4's refresh for the rest, where the walk was (C: pstamp_rest, pstamp_frame); in 'check' the whole walk
//! runs with the comparing refresh instead.
use x4::Address;
use x4::c::Opaque;
use x4::data::{navigation_controller, thread_state};
use x4::guard::finally;

use super::c_api;
use super::list_compute::us_since;
use super::stamps_write::{Refresh, Sync, read_bank_word, sync_fn};
use super::state::{STATE, TABLES, stage};

/// X4's own RefreshFromPathingState.
fn x4_refresh() -> Refresh {
    Some(navigation_controller::function::REFRESH_FROM_PATHING_STATE.as_c_fn::<extern "C" fn(Opaque)>())
}

/// X4's refresh for every queued controller at the step's time, counting stores other than the expected two.
fn late_refresh(refresh: Refresh, now: f64) {
    for i in 0..STATE.step.late_count.get() {
        let c = TABLES.late.at(i as usize);
        refresh.expect("refresh")(Opaque::of_value(c.value()));
        let when = c.offset(navigation_controller::proposed::REFRESH_TIME).load_plain::<f64>();
        if when != now
            || c.offset(navigation_controller::REFRESHED_BANK).load_plain::<u32>() != STATE.step.bank.get()
        {
            STATE.counts.unexpected.bump();
        }
    }
}

/// The queued controllers through `refresh` under the step's time (the game's time stands still inside
/// path_release); the thread's game time words are restored whatever happens inside (C's __finally).
pub fn rest(refresh: Refresh, sync: Sync, tls: Address) -> bool {
    let time_word = tls.offset(thread_state::GAME_TIME);
    let previous_word = tls.offset(thread_state::PREVIOUS_TIME);
    let saved_time = time_word.load_plain::<u64>();
    let saved_previous = previous_word.load_plain::<u64>();
    let t0 = x4::os::performance_counter();
    c_api::path_det_stage_set(c"late_time");
    let ok = finally(
        || {
            sync.expect("sync")();
            let now = time_word.load_plain::<f64>();
            if now != STATE.step.now.get() {
                return false;
            }
            late_refresh(refresh, now);
            c_api::path_det_stage_set(c"done");
            stage(c"done");
            true
        },
        || {
            time_word.store_plain::<u64>(saved_time);
            previous_word.store_plain::<u64>(saved_previous);
        },
    );
    let late_us = us_since(t0);
    STATE.timings.late_us.set(late_us);
    STATE.timings.sum_late_us.set(STATE.timings.sum_late_us.get().wrapping_add(late_us));
    c_api::path_det_times_set(
        STATE.timings.plain_us.get().wrapping_add(late_us),
        STATE.timings.list_us.get(),
    );
    ok
}

/// 'check': the whole walk with the comparing refresh, then whether it reached the listed controllers in order.
fn check_frame(manager: Address, sync: Sync, tls: Address) -> bool {
    STATE.step.recorded.set(false);
    STATE.step.check_at.set(0);
    STATE.step.check_original.set(x4_refresh());
    let ok = c_api::path_det_refresh_frame_checked(
        sync,
        manager,
        tls,
        x4::image::address(navigation_controller::global::VTABLE.rva),
        read_bank_word(),
    );
    if ok
        && (STATE.step.check_at.get() != STATE.step.count.get()
            || STATE.step.check_walk.get() != c_api::path_det_walk_hash())
    {
        STATE.counts.check_list.bump();
    }
    STATE.counts.steps.bump();
    stage(c"checked");
    ok
}

/// path_release where the walk runs (instead of path_det_frame).
pub fn frame(manager: Address) -> bool {
    if !STATE.step.open.is_set() && !STATE.step.recorded.is_set() {
        return c_api::path_det_frame(manager) != 0;
    }
    let slots = x4::tls::slot_array();
    if slots.is_null() || slots.load_plain::<Address>().is_null() {
        c_api::path_det_stage_set(c"tls");
        return false;
    }
    let sync = sync_fn();
    c_api::path_det_walk_begin(x4::os::thread_id());
    let ok = if STATE.step.open.is_set() {
        STATE.step.open.set(false);
        let direct = if c_api::path_det_fast() == 1 { c_api::nrw_walk_refresh() } else { None };
        if direct.is_some() {
            c_api::path_det_direct_count();
        }
        rest(if direct.is_some() { direct } else { x4_refresh() }, sync, slots.load_plain::<Address>())
    } else {
        check_frame(manager, sync, slots.load_plain::<Address>())
    };
    c_api::path_det_walk_end();
    ok
}
