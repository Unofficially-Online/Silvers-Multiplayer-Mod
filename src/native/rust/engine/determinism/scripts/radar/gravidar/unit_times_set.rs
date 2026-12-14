//! The fixture actors' units: their scan times set at registration so the first scan is the same on every PC
//! (C's gravidar_initialize_unit_with, gravidar_register_with).
use x4::c::Opaque;
use x4::data::{active_gravidar_unit, gravidar, gravidar_unit, thread_state};
use x4::sync::X4Lock;
use x4::{Address, gate, image, tls};

use super::c_api;
use super::state::STATE;
use super::types::FindUnitFn;

/// The unit registered for slot `slot` (0-based), NULL none.
fn initialized(slot: usize) -> Address {
    Address::new(STATE.initialized.at(slot).value())
}

/// Fixture actor `actor`'s unit gets the scan times {time - dt, time - dt, time} under its lock (`keep`:
/// its loaded times stay); false for a non-ship, a bad time, class or owner (C's gravidar_initialize_unit_with).
pub fn initialize_unit_with(actor: u32, unit: Address, time: f64, keep: bool) -> bool {
    if !c_api::actor_is_ship(actor) || !time.is_finite() {
        return false;
    }
    let Some(vtable) = unit.read::<usize>() else {
        return false;
    };
    if vtable != image::address(active_gravidar_unit::global::VTABLE.rva).value() {
        return false;
    }
    let Some(id) = unit.offset(gravidar_unit::OWNER_ID).read::<u64>() else {
        return false;
    };
    let slot = actor as usize - 1;
    if id == 0 || id != c_api::actor_id(slot as u32) {
        return false;
    }
    if !initialized(slot).is_null() {
        return initialized(slot) == unit;
    }
    if keep {
        STATE.initialized.set_at(slot, Opaque::of_value(unit.value()));
        STATE.kept.bump();
        return true;
    }
    let times_at = unit.offset(active_gravidar_unit::LAST_SCAN_TIME);
    X4Lock::at(unit.offset(gravidar_unit::LOCK)).plain(|| {
        let before = [0, 8, 16].map(|at| times_at.offset(at).load_plain::<u64>());
        STATE.initial_before.set_at(slot, before);
        let times = [time - c_api::step_dt(), time - c_api::step_dt(), time].map(f64::to_bits);
        for (i, bits) in times.iter().enumerate() {
            times_at.offset(i * 8).store_plain::<u64>(*bits);
        }
        STATE.initial_after.set_at(slot, times);
    });
    STATE.initialized.set_at(slot, Opaque::of_value(unit.value()));
    STATE.inits.bump();
    true
}

/// Fixture actor `actor`'s unit found in the idle worker's bucket and its times set: true when done or
/// nothing to do, false otherwise (C's gravidar_register_with).
pub fn register_with(actor: u32, keep: bool) -> bool {
    let slot = actor as usize - 1;
    if STATE.initial.get() == 0 || !initialized(slot).is_null() {
        return true;
    }
    let worker = image::load_global(&gravidar::global::INSTANCE);
    let slots = tls::slot_array();
    if worker.is_null() || slots.is_null() {
        return false;
    }
    let block = slots.load_plain::<usize>();
    if block == 0 || !gate::on_frame_thread() {
        return false;
    }
    let Some(time_bits) = Address::new(block).offset(thread_state::GAME_TIME).read::<u64>() else {
        return false;
    };
    let time = f64::from_bits(time_bits);
    if !time.is_finite() {
        return false;
    }
    let ready = X4Lock::at(worker.offset(gravidar::READY_LOCK))
        .plain(|| worker.offset(gravidar::IDLE).load_plain::<u8>() == 1);
    if !ready {
        return false;
    }
    let id = c_api::actor_id(slot as u32);
    let stride = gravidar::proposed::BUCKET_LOCK_STRIDE as usize;
    let bucket = worker.offset(gravidar::BUCKET_LOCKS + (id & 255) as usize * stride);
    X4Lock::at(bucket).plain(|| {
        let find = gravidar::function::FIND_UNIT.as_c_fn::<FindUnitFn>();
        let unit = Address::new(find(Opaque::of_value(worker.value()), id).value());
        !unit.is_null() && initialize_unit_with(actor, unit, time, keep)
    })
}
