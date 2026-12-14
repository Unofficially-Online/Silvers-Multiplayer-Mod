//! A tree entry's records into field objects (C's rc_fill_slot, rc_fill_radius_sq, rc_fill_insert, rc_fill_far,
//! rc_fill_field): each record of an entry's list within the field's radius of any of the points goes into the
//! field's pending tree as X4's render pass puts it there, then leaves the list (X4's node freed). A record clearly
//! out of every point's reach by position + drift * age is skipped; every 256th such answer is checked against X4's
//! place and a difference ends the shortcut (rc_fill_far_off). Plain loads and stores of X4's structures (as C),
//! the field's own CRITICAL_SECTION around its tree. Floats in C's order, no contraction (SIM-FLOAT: the radius
//! and the distances decide which records become objects).
#![allow(clippy::neg_cmp_op_on_partial_ord)] // C's `!(x <= y)` / `!(x > y)` take a NaN as C does
use x4::c::Opaque;
use x4::data::{field, region, region_entry_field, region_record, region_record_node};
use x4::facts::{CFn, Slot};
use x4::sync::X4Lock;
use x4::{Address, Ordering, image};

use super::super::state::STATE;
use super::field_fill_calls::FillCalls;

/// Floats per radius row (value, -, -, radius, chunk).
const ROW_FLOATS: usize = 5;
/// The radius of a row.
const ROW_RADIUS: usize = 3;
/// The store level of a row (an int32 in the fifth float's place).
const ROW_LEVEL: usize = 4;
/// A new tree node's value (key, record) (C's node + 0x20).
const NODE_VALUE: usize = 0x20;
/// A new tree node's colour / leaf word, set 1 (C's node + 0x18).
const NODE_FLAG: usize = 0x18;
/// A list node's previous link.
const PREV: usize = 8;

/// `extern "C" fn(field) -> f32` (the field's value).
type ValueFn = extern "C" fn(Opaque) -> f32;
/// `extern "C" fn(field) -> char` (the field places objects).
type PlacesFn = extern "C" fn(Opaque) -> i8;
/// `extern "C" fn(field) -> *const {begin, end}` (the field's variants).
type VariantsFn = extern "C" fn(Opaque) -> *const usize;

/// A 16-byte aligned 4x4 float out (C's `__declspec(align(16)) float m[16]`).
#[repr(C, align(16))]
struct Matrix([f32; 16]);

/// An address as C's `void *`.
fn opaque(at: Address) -> Opaque {
    Opaque::of_value(at.value())
}

/// The word at `at` as an address.
fn word(at: Address) -> Address {
    Address::new(at.load_plain::<usize>())
}

/// The raw vtable entry at byte `offset` of `object` (C's `(*(void ***)object)[offset / 8]`; no guard, as C).
pub fn slot(object: Address, offset: u32) -> Address {
    word(word(object).offset((offset / 8) as usize * 8))
}

/// The function in vtable slot `which` of `object` (C's cast of rc_fill_slot).
fn slot_fn<F: CFn>(object: Address, which: Slot) -> F {
    slot(object, which.0 * 8).as_c_fn::<F>().expect("the field's vtable entry")
}

/// The field's radii row (value, -, -, radius, level): the first row whose value [0] is <= the field's value,
/// else the last row (as Field::vfunc10, the render pass and the record return 0xeed700 look it up).
pub fn radius_row(field: Address) -> Address {
    let value = slot_fn::<ValueFn>(field, field::slot::GET_VALUE)(opaque(field));
    let table = word(image::address(region::global::RADIUS_ROWS.rva));
    let (begin, end) = (word(table), word(table.offset(8)));
    let row_bytes = ROW_FLOATS * 4;
    let mut p = begin;
    while p != end && !(p.load_plain::<f32>() <= value) {
        p = p.offset(row_bytes);
    }
    if p == end {
        p = Address::new(end.value().wrapping_sub(row_bytes));
    }
    p
}

/// The field's radius, squared, as Field::vfunc10 and the render pass take it: its radii row's radius [3].
pub fn radius_sq(field: Address) -> f32 {
    let radius = radius_row(field).offset(ROW_RADIUS * 4).load_plain::<f32>();
    radius * radius
}

/// The store level a field's objects are generated in (C's rc_fill_chunk): its radii row's level [4], an
/// int32 (store levels and their keys are integers, not floats).
pub fn level(field: Address) -> i32 {
    radius_row(field).offset(ROW_LEVEL * 4).load_plain::<i32>()
}

/// {cell -> record} into the field's pending tree (root +0x58, leftmost +0x70, count +0x78) under the field's lock,
/// as the render pass does: X4's emplace, or into an empty tree the first node by hand.
pub fn insert(c: &FillCalls, field: Address, cell: Address, record: Address) {
    let tree = field.offset(field::PENDING_TREE);
    let mut key = opaque(cell);
    X4Lock::at(field.offset(field::LOCK)).plain(|| {
        if !word(field.offset(field::PENDING_ROOT)).is_null() {
            let mut out = [0u8; 16];
            let emplace = c.emplace.expect("rc_fill_calls().emplace");
            emplace(
                opaque(tree),
                Opaque::of_value(out.as_mut_ptr() as usize),
                Opaque::NULL,
                &mut key,
                opaque(record),
            );
        } else {
            let node = Address::new(c.node.expect("rc_fill_calls().node")(opaque(tree)).value());
            field.offset(field::PENDING_ROOT).store_plain(node.value());
            field.offset(field::PENDING_LEFTMOST).store_plain(node.value());
            node.store_plain(tree.value());
            c.construct.expect("rc_fill_calls().construct")(
                opaque(node.offset(NODE_VALUE)),
                &mut key,
                opaque(record),
            );
            field.offset(field::PENDING_COUNT).store_plain(1u64);
            node.offset(NODE_FLAG).store_plain(1u32);
        }
    });
}

/// The record lies clearly out of reach of every point at `now`: by position + drift * age, its squared distance
/// over the squared `radius` plus 0.2% and 1 for each (false without points, and for a NaN anywhere).
pub fn far(record: Address, now: f64, at: &[[f32; 3]], radius: f32) -> bool {
    let mut pos = record.load_plain::<[f32; 3]>();
    let drift = record.offset(region_record::proposed::DRIFT).load_plain::<[f32; 3]>();
    let placed = record.offset(region_record::proposed::PLACED_TIME).load_plain::<f64>();
    let age = (now - placed) as f32;
    let limit = radius * 1.002f32 + 1.0f32;
    for (p, d) in pos.iter_mut().zip(drift) {
        *p += age * d;
    }
    for point in at {
        let (dx, dy, dz) = (pos[0] - point[0], pos[1] - point[1], pos[2] - point[2]);
        if !(dx * dx + dy * dy + dz * dz > limit) {
            return false;
        }
    }
    !at.is_empty()
}

/// One entry tree node `hit`: its records within the field's radius of any point (in `zone`'s axes) become the
/// field's; none when the list is empty, the field makes no objects, has no variants or a pending tree already.
pub fn field(c: &FillCalls, cell: Address, hit: Address, zone: Address, at: &[[f32; 3]], now: f64) {
    let field = word(hit.offset(region_entry_field::proposed::KEY));
    let count = hit.offset(region_entry_field::proposed::COUNT);
    if count.load_plain::<u64>() == 0 {
        return;
    }
    if field.is_null() || slot_fn::<PlacesFn>(field, field::slot::PLACES_OBJECTS)(opaque(field)) == 0 {
        return;
    }
    let variants =
        Address::new(slot_fn::<VariantsFn>(field, field::slot::GET_VARIANTS)(opaque(field)) as usize);
    if word(variants) == word(variants.offset(8)) {
        return;
    }
    let lock = X4Lock::at(field.offset(field::LOCK));
    if lock.plain(|| field.offset(field::PENDING_COUNT).load_plain::<u64>() != 0) {
        return;
    }
    let radius = radius_sq(field);
    let list = word(hit.offset(region_entry_field::proposed::LIST));
    let mut node = word(list);
    while node != list {
        let next = word(node);
        let record = node.offset(region_record_node::proposed::RECORD);
        if node.offset(region_record_node::proposed::CONSUMED).load_plain::<u8>() != 0 {
            node = next;
            continue;
        }
        STATE.fill_nodes.fetch_add(1, Ordering::SeqCst);
        // only in the cell's own axes ('views'): another zone's are X4's to compose
        let far_away =
            zone == cell && STATE.fill_far_off.load(Ordering::SeqCst) == 0 && far(record, now, at, radius);
        if far_away && (STATE.fill_fars.fetch_add(1, Ordering::SeqCst).wrapping_add(1) & 255) != 0 {
            node = next;
            continue;
        }
        let mut m = Matrix([0.0; 16]);
        c.position.expect("rc_fill_calls().position")(
            opaque(record),
            m.0.as_mut_ptr(),
            opaque(zone),
            opaque(cell),
            0,
        );
        let inside = at.iter().any(|point| {
            let (dx, dy, dz) = (m.0[0] - point[0], m.0[1] - point[1], m.0[2] - point[2]);
            dx * dx + dy * dy + dz * dz <= radius
        });
        if far_away {
            STATE.fill_far_checked.fetch_add(1, Ordering::SeqCst);
            if inside {
                STATE.fill_far_bad.fetch_add(1, Ordering::SeqCst);
                STATE.fill_far_off.swap(1, Ordering::SeqCst);
            }
        }
        if !inside {
            node = next;
            continue;
        }
        insert(c, field, cell, record);
        let prev = word(node.offset(PREV));
        prev.store_plain(next.value());
        next.offset(PREV).store_plain(prev.value());
        count.store_plain(count.load_plain::<u64>().wrapping_sub(1));
        c.release.expect("rc_fill_calls().release")(
            opaque(node),
            region_record_node::proposed::SIZE as usize,
        );
        STATE.fill_spawned.fetch_add(1, Ordering::SeqCst);
        node = next;
    }
}
