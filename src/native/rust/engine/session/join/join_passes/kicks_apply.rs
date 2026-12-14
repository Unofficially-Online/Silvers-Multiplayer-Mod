//! MoveWorker::Run's kicks of the traffic and region passes, made from the main thread with the MoveWorker parked:
//! the same conditions, X4's task lock, the ready byte and the wake of a parked pass thread (C's jpass_kick_traffic,
//! jpass_kick_region).
use x4::Address;
use x4::data::{mass_traffic_task, mass_traffic_update_task, region_manager, region_manager_task};
use x4::sync::X4Lock;

use super::c_api::{PASS_REGION, PASS_SYNC, PASS_TRAFFIC, pass_mode, pass_task, set_wake};
use super::state::STATE;

/// The traffic pass's kick: skipped as MoveWorker::Run skips it (conditions a or b set and c clear).
pub fn kick_traffic() {
    let task = pass_task(PASS_TRAFFIC);
    if pass_mode(PASS_TRAFFIC) != PASS_SYNC || task.is_null() {
        return;
    }
    let Some(a) = task.offset(mass_traffic_task::proposed::CONDITION_A).read::<i32>() else {
        return;
    };
    let Some(b) = task.offset(mass_traffic_task::proposed::CONDITION_B).read::<i32>() else {
        return;
    };
    let Some(c) = task.offset(mass_traffic_task::proposed::CONDITION_C).read::<i32>() else {
        return;
    };
    if (a != 0 || b != 0) && c == 0 {
        return;
    }
    X4Lock::at(task.offset(mass_traffic_update_task::WAKE_LOCK)).plain(|| {
        let ready = task.offset(mass_traffic_update_task::READY);
        if ready.load_plain::<u8>() != 0 {
            ready.store_plain::<u8>(0);
            wake_parked(
                task.offset(mass_traffic_task::proposed::THREAD_PARKED),
                task.offset(mass_traffic_task::proposed::WAKE_EVENT),
            );
            STATE.kicks.bump();
        }
    });
}

/// The region pass's kick: none without work (both counts clear) or while the pass runs.
pub fn kick_region() {
    let task = pass_task(PASS_REGION);
    if pass_mode(PASS_REGION) != PASS_SYNC || task.is_null() {
        return;
    }
    let Some(a) = task.offset(region_manager_task::proposed::WORK_A).read::<i32>() else {
        return;
    };
    let Some(b) = task.offset(region_manager_task::proposed::WORK_B).read::<i32>() else {
        return;
    };
    if a == 0 && b == 0 {
        return;
    }
    X4Lock::at(task.offset(region_manager::LOCK_118)).plain(|| {
        let ready = task.offset(region_manager::READY);
        let idle =
            task.offset(region_manager_task::proposed::BUSY).read::<i32>().is_some_and(|busy| busy == 0);
        if idle && ready.load_plain::<u8>() != 0 {
            ready.store_plain::<u8>(0);
            wake_parked(
                task.offset(region_manager_task::proposed::THREAD_PARKED),
                task.offset(region_manager_task::proposed::WAKE_EVENT),
            );
            STATE.kicks.bump();
        }
    });
}

/// SetEvent on the pass thread's wake event when the thread is parked (both words read guarded, as C's).
fn wake_parked(parked: Address, wake: Address) {
    if parked.read::<i32>().is_some_and(|parked| parked != 0)
        && let Some(event) = wake.read::<Address>()
        && !event.is_null()
    {
        set_wake(event);
    }
}
