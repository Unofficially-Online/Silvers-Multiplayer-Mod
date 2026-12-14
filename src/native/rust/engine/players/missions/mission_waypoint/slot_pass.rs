//! One slot's waypoint and the slots' pass (C's amw_entry, amw_compute, amw_pass).
use core::ffi::c_void;
use x4::c::Opaque;
use x4::{Address, Ordering};

use super::c_api;
use super::state::{STATE, WORK};
use super::types::{
    COPY, CopyFn, ENTRY_TARGETS, FREE, LAST_SLOT, PERIOD, PHASE, RECORD_WAYPOINT, ROUTE, RecordOp,
};

/// The manager's missions vector: begin and end words (ui_missions' UIMIS_MISSIONS).
const MISSIONS: usize = x4::data::mission_manager::MISSIONS;

/// The manager's mission entry with this ID (each entry's ID first), None when there is none, the vector
/// is unreadable or longer than missions per player reads (MPP_MISSIONS_MAX).
fn entry(manager: Address, id: u64) -> Option<Address> {
    let (mut begin, mut end) = (0u64, 0u64);
    if manager.is_null()
        || id == 0
        || !c_api::sample_u64(manager.offset(MISSIONS), &mut begin)
        || !c_api::sample_u64(manager.offset(MISSIONS + 8), &mut end)
        || begin == 0
        || end < begin
    {
        return None;
    }
    let size = c_api::mission_entry_bytes();
    let n = (end - begin) as usize / size;
    if n > c_api::missions_max() {
        return None;
    }
    for i in 0..n {
        let at = Address::new(begin as usize + i * size);
        let mut found = 0u64;
        if !c_api::sample_u64(at, &mut found) {
            return None;
        }
        if found == id {
            return Some(at);
        }
    }
    None
}

/// X4's update steps for one entry, into the work record, from X4's player as it is now: copy, route,
/// free; the waypoint's ID (0 none).
fn compute(entry: Address) -> u64 {
    let tests = &STATE.tests;
    let copy = tests.copy.get().unwrap_or_else(|| COPY.as_c_fn::<CopyFn>());
    let route = tests.route.get().unwrap_or_else(|| ROUTE.as_c_fn::<RecordOp>());
    let release = tests.free.get().unwrap_or_else(|| FREE.as_c_fn::<RecordOp>());
    let work = Opaque::of_value(WORK.as_ptr() as usize);
    WORK.fill(0);
    copy(work, entry.offset(ENTRY_TARGETS).as_c().cast_const().cast::<c_void>());
    route(work);
    let mut id = [0u8; 8];
    id.copy_from_slice(&WORK.bytes_mut()[RECORD_WAYPOINT..RECORD_WAYPOINT + 8]);
    release(work);
    u64::from_le_bytes(id)
}

/// The slots' pass (frame thread, no scope open): every slot's waypoint at its phase, or when its
/// simulation active mission changed; slot 1 from X4's own player, slot k inside slot k's scope.
pub fn pass(tick: u64) {
    if STATE.installed.get() == 0 || !c_api::pass_open() {
        return;
    }
    let manager = c_api::manager();
    if manager.is_null() {
        return;
    }
    for k in 1..=LAST_SLOT {
        // Slot 1's once the first frame learnt it.
        if (k >= 2 && c_api::slot_player(k).is_null()) || (k == 1 && !c_api::a1_known()) {
            continue;
        }
        let slot = k as usize;
        let mission = c_api::active_mission(k);
        if STATE.known.at(slot) != 0 && mission == STATE.mission.at(slot) && tick % PERIOD != PHASE {
            continue;
        }
        let Some(entry) = entry(manager, mission) else {
            STATE.id.set_at(slot, 0);
            STATE.mission.set_at(slot, mission);
            STATE.known.set_at(slot, 1);
            continue;
        };
        if k >= 2 && !c_api::scope_enter(k) {
            STATE.counts.refused.fetch_add(1, Ordering::SeqCst);
            continue;
        }
        let id = compute(entry);
        if k >= 2 {
            c_api::scope_leave(k);
        }
        STATE.id.set_at(slot, id);
        STATE.mission.set_at(slot, mission);
        STATE.known.set_at(slot, 1);
        STATE.counts.refreshes.fetch_add(1, Ordering::SeqCst);
    }
}
