//! Admission (boot phase 3, after the Gravidar boot drain, before frame 1): every active radar unit's scan times
//! back to the constructor's (C: gdl_unit, gdl_admit).
use x4::Address;
use x4::data::{active_gravidar_unit, gravidar, gravidar_unit};
use x4::sync::X4Lock;

use super::c_api;
use super::state::{STATE, stage};
use super::types::{UNSET_SCAN_TIMES, WORKER_IDLE};

/// One unit of the table walk: an active unit's times back to the constructor's; false when unreadable.
pub fn unit_set(unit: Address) -> bool {
    let Some(vtable) = unit.read::<Address>() else {
        return false;
    };
    if vtable != x4::image::address(active_gravidar_unit::global::VTABLE.rva) {
        return true; // passive: no scan times
    }
    STATE.units_active.set(STATE.units_active.get().wrapping_add(1));
    X4Lock::at(unit.offset(gravidar_unit::LOCK)).plain(|| {
        let times_at = unit.offset(active_gravidar_unit::LAST_SCAN_TIME);
        let mut times = [0.0f64; 3];
        let ok = times_at.read_slice(&mut times);
        if ok && times.map(f64::to_bits) != UNSET_SCAN_TIMES.map(f64::to_bits) {
            times_at.store_plain::<[f64; 3]>(UNSET_SCAN_TIMES);
            STATE.units_rebased.set(STATE.units_rebased.get().wrapping_add(1));
        }
        ok
    })
}

/// The Gravidar worker when it is X4's and idle; the stage says why not.
fn idle_worker() -> Option<Address> {
    let worker = x4::image::load_global(&gravidar::global::INSTANCE);
    let vtable = if worker.is_null() { None } else { worker.read::<Address>() };
    if vtable != Some(x4::image::address(gravidar::global::VTABLE.rva)) {
        stage(c"worker");
        return None;
    }
    let ready = X4Lock::at(worker.offset(gravidar::READY_LOCK))
        .plain(|| worker.offset(gravidar::IDLE).load_plain::<u8>());
    if ready != WORKER_IDLE {
        stage(c"busy");
        return None;
    }
    Some(worker)
}

/// Admit: reset every active unit's scan times, bucket by bucket under X4's bucket locks; true when done.
pub fn admit() -> bool {
    if !STATE.armed.is_set() || STATE.admitted.is_set() {
        return true;
    }
    let Some(worker) = idle_worker() else {
        return false;
    };
    STATE.units_rebased.set(0);
    STATE.units_active.set(0);
    for b in 0..gravidar::UNIT_BUCKETS as usize {
        let lock =
            worker.offset(gravidar::BUCKET_LOCKS + b * gravidar::proposed::BUCKET_LOCK_STRIDE as usize);
        let tree = worker.offset(gravidar::BUCKET_TREES + b * gravidar::BUCKET_TREE_STRIDE as usize);
        if !X4Lock::at(lock).plain(|| c_api::units_walk(tree)) {
            stage(c"units");
            return false;
        }
    }
    STATE.admitted.set(true);
    stage(c"admitted");
    true
}
