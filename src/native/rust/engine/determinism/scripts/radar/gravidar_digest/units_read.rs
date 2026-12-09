//! Radar units: the key of an X4 object, one unit's digest terms, and the walk over a bucket's unit tree.
use x4::data::{active_gravidar_unit, gravidar_unit, gravidar_unit_tree, x4_tree_node};
use x4::{Address, image};

use super::c_api;
use super::changes_log::{add, mix, track};
use super::state::{NODE_CAP, RowKind, STATE, count};

/// A class RVA for a vtable outside X4's image.
const NO_CLASS_RVA: u32 = 0xffff_ffff;
/// Nodes the in-order walk may stack.
const STACK_MAX: usize = 64;

/// The key of a runtime ID that was read (None: unreadable) and the key's class; 0 without a key.
fn key_of_runtime(runtime: Option<u64>) -> (u64, u32) {
    let mut klass = c_api::KEY_NONE;
    match runtime {
        Some(runtime) if runtime != 0 => (c_api::world_key(runtime, &mut klass), klass),
        _ => (0, klass),
    }
}

/// The key of an X4 component (its runtime ID's portable key) and the key's class; 0 without a key.
pub fn component_key(component: Option<Address>) -> (u64, u32) {
    let runtime = component.and_then(|object| object.component()).and_then(|object| object.runtime_id());
    key_of_runtime(runtime)
}

/// The key of a radar unit (its owner's runtime ID) and the key's class; 0 without a key.
fn unit_key(unit: Address) -> (u64, u32) {
    key_of_runtime(unit.offset(gravidar_unit::OWNER_ID).read::<u64>())
}

/// The class RVA of a unit's vtable: its RVA in X4's image, or all ones outside it.
fn class_rva(vtable: usize) -> u32 {
    if vtable != 0 && vtable >= image::base() as usize && vtable < image::p(image::IMAGE_SPAN) as usize {
        image::r(vtable as *const u8)
    } else {
        NO_CLASS_RVA
    }
}

/// One unit into this tick's sums; always true (the walk goes on).
pub fn unit_digest(unit: Address) -> bool {
    let (key, klass) = unit_key(unit);
    let mut times = [0u64; 3];
    if key == 0 {
        count(&STATE.unmapped);
        return true;
    }
    let factor = unit.offset(gravidar_unit::RADAR_FACTOR).read::<u32>().unwrap_or(0);
    let vtable = unit.read::<usize>().unwrap_or(0);
    let active = vtable == image::p(active_gravidar_unit::global::VTABLE.rva) as usize;
    let rva = class_rva(vtable);
    add(&STATE.factors, mix(key ^ mix(u64::from(factor))));
    if active {
        if let Some(read) = unit.offset(active_gravidar_unit::LAST_SCAN_TIME).read::<[u64; 3]>() {
            times = read;
        }
        add(&STATE.times, mix(key ^ mix(times[0] ^ mix(times[1] ^ mix(times[2])))));
    } else {
        count(&STATE.passive);
    }
    add(&STATE.classes, mix(key ^ mix(u64::from(rva))));
    count(&STATE.units);
    let kind = if active { RowKind::ACTIVE } else { RowKind::PASSIVE };
    track(kind, klass, key, factor, rva, &times);
    true
}

/// In-order walk of one bucket's tree; `visit` returning false stops it. false: a read failed, the tree is too
/// deep or too big, or `visit` stopped.
pub fn tree_walk(head: Address, visit: &mut dyn FnMut(Address) -> bool) -> bool {
    let mut stack = [Address::NULL; STACK_MAX];
    let mut depth = 0usize;
    let mut count = 0usize;
    let Some(mut node) = head.offset(gravidar_unit_tree::proposed::ROOT).read::<Address>() else {
        return false;
    };
    while !node.is_null() || depth != 0 {
        while !node.is_null() {
            count += 1;
            if depth == STACK_MAX || count > NODE_CAP {
                return false;
            }
            stack[depth] = node;
            depth += 1;
            let Some(left) = node.offset(x4_tree_node::LEFT).read::<Address>() else { return false };
            node = left;
        }
        depth -= 1;
        node = stack[depth];
        let Some(unit) = node.offset(gravidar_unit_tree::NODE_UNIT).read::<Address>() else { return false };
        if !unit.is_null() && !visit(unit) {
            return false;
        }
        let Some(right) = node.offset(gravidar_unit_tree::NODE_RIGHT).read::<Address>() else { return false };
        node = right;
    }
    true
}
