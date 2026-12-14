//! X4's two gate entries (vtable slots 674 and 1068): X4's own function first, then the sweep or the mark that
//! X4's trigger took a noted ship (or a ship that carries it).
use x4::data::component;
use x4::{Address, Ordering};

use super::c_api;
use super::crossings_note::sweep;
use super::lock_take::locked;
use super::state::STATE;
use super::types::CARRIER_DEPTH;

/// Gate slot 674 (C's gsw_update): X4's update, then the sweep while installed.
pub fn update(gate: Address) {
    c_api::update_native(gate);
    if STATE.installed.get() != 0 {
        sweep(gate);
    }
}

/// Whether `object` or one of its first carriers is the ship `ship_id`.
fn carries(object: Address, ship_id: u64) -> bool {
    let mut a = object;
    for _ in 0..CARRIER_DEPTH {
        if a.is_null() {
            return false;
        }
        if a.offset(component::RUNTIME_ID.offset).read::<u64>() == Some(ship_id) {
            return true;
        }
        match a.offset(component::PARENT.offset).read::<usize>() {
            Some(parent) => a = Address::new(parent),
            None => return false,
        }
    }
    false
}

/// Gate slot 1068 (C's gsw_trigger): X4's trigger, then every record of this gate whose ship `object` is (or
/// carries) is marked touched, a pending crossing taken.
pub fn trigger(gate: Address, object: Address) {
    c_api::trigger_native(gate, object);
    if STATE.installed.get() == 0 || gate.is_null() || object.is_null() {
        return;
    }
    let Some(gate_id) = gate.offset(component::RUNTIME_ID.offset).read::<u64>() else {
        return;
    };
    locked(|| {
        STATE.entries.with_mut(|entries| {
            for e in entries.iter_mut() {
                if e.used == 0 || e.gate_id != gate_id || !carries(object, e.ship_id) {
                    continue;
                }
                if e.pending != 0 && e.taken == 0 {
                    STATE.taken.fetch_add(1, Ordering::SeqCst);
                    e.taken = 1;
                }
                e.touched = 1;
            }
        });
    });
}
