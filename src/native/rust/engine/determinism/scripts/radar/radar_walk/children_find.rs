//! Our copy of X4's walk over a component's published children (COLLECT_DESCENDANTS): X4's own filters asked in
//! the same order, so the scan gets the same objects in the same order; the next children are fetched ahead,
//! with loads the walk makes itself a moment later and only of lines already asked for.
use x4::c::Opaque;
use x4::data::component;
use x4::{Address, mem};

use super::c_api;
use super::state::STATE;
use super::types::{
    AHEAD_FAR, AHEAD_FIRST, AHEAD_VECTOR, CHECK_MAX, DESCEND_AFTER, FILTER_ACCEPTS_SLOT, FilterFn,
};
use super::types::{VECTOR_END, VECTOR_ROOM};

/// Bytes of one pointer in X4's vectors.
const WORD: usize = 8;

/// Where the walk puts what it takes: the scan's X4 vector, or check mode's own vector (its next index).
pub enum Out {
    /// X4's vector (C's rwalk_vector at this address).
    X4(Address),
    /// Check mode's own vector, by the count of entries pushed so far.
    Own(usize),
}

/// The component's children vector field in view-cache bank `bank` (a byte offset): its begin word.
pub(super) fn children_field(object: Address, bank: usize) -> Address {
    object.offset(component::proposed::VIEW_CHILDREN + bank)
}

/// X4's filter's answer for `object` through its "accepts" entry (C's rwalk_ask): nonzero takes it.
pub fn ask(filter: Address, object: Address) -> u8 {
    let vtable = filter.load_plain::<Address>();
    let accepts = vtable.offset(FILTER_ACCEPTS_SLOT * WORD).load_plain::<Address>();
    let call = accepts.as_c_fn::<FilterFn>().expect("component filter's accepts entry");
    call(Opaque::of_value(filter.value()), Opaque::of_value(object.value()))
}

/// Put `object` at the end of `out` (C's rwalk_push): X4's vector grows by X4's own growth when full; the own
/// vector counts entries past its room without storing them.
pub(super) fn push(out: &mut Out, object: Address) {
    match out {
        Out::X4(vector) => {
            let end = vector.offset(VECTOR_END).load_plain::<Address>();
            if end.value() != vector.offset(VECTOR_ROOM).load_plain::<Address>().value() {
                end.store_plain(object);
                vector.offset(VECTOR_END).store_plain(end.offset(WORD));
                return;
            }
            c_api::grow(*vector, end, object);
        }
        Out::Own(count) => {
            // C stores while its end differs from its room: entries past the room are counted only (deviation).
            if *count < CHECK_MAX {
                STATE.own.set_at(*count, object.value());
            }
            *count += 1;
        }
    }
}

/// The child `ahead` places after `at`, when that place is before `end` (C's `at + n < end && at[n]`).
fn child_ahead(at: Address, end: Address, ahead: usize) -> Option<Address> {
    let place = at.offset(ahead * WORD);
    if place.value() >= end.value() {
        return None;
    }
    let child = place.load_plain::<Address>();
    if child.is_null() { None } else { Some(child) }
}

/// Fetch the children ahead of place `at` (C's rwalk_ahead): the far child's two lines, a nearer child's
/// children vector, and the nearest one's first child.
fn ahead_fetch(at: Address, end: Address, bank: usize) {
    if let Some(far) = child_ahead(at, end, AHEAD_FAR) {
        mem::prefetch(far);
        mem::prefetch(children_field(far, bank));
    }
    if let Some(near) = child_ahead(at, end, AHEAD_VECTOR) {
        mem::prefetch(children_field(near, bank).load_plain::<Address>());
    }
    if let Some(next) = child_ahead(at, end, AHEAD_FIRST) {
        let field = children_field(next, bank);
        let begin = field.load_plain::<Address>();
        let last = field.offset(WORD).load_plain::<Address>();
        // The vector's first entry is read only when it has one.
        if begin.value() != last.value() {
            let first = begin.load_plain::<Address>();
            if !first.is_null() {
                mem::prefetch(first);
                mem::prefetch(children_field(first, bank));
            }
        }
    }
}

/// The descend filter's record (C's rwalk_descend) is read at each use, as C reads it.
pub(super) fn descend_filter(descend: Address) -> Address {
    descend.load_plain::<Address>()
}

/// 1 when the descend filter is asked after the accept filter.
pub(super) fn descend_after(descend: Address) -> bool {
    descend.offset(DESCEND_AFTER).load_plain::<u8>() != 0
}

/// Walk `component`'s children in bank `bank` depth first into `out` (C's rwalk_run); `descend` NULL: every
/// child is descended into. Counts the children visited and the objects taken.
pub fn children_find(
    component: Address,
    out: &mut Out,
    accept: Address,
    descend: Address,
    bank: usize,
    counts: &mut (i64, i64),
) {
    let field = children_field(component, bank);
    let mut at = field.load_plain::<Address>();
    let end = field.offset(WORD).load_plain::<Address>();
    let first_far = at.value().wrapping_add(AHEAD_FAR * WORD);
    let mut p = at;
    while p.value() < end.value() && p.value() < first_far {
        let child = p.load_plain::<Address>();
        if !child.is_null() {
            mem::prefetch(child);
            mem::prefetch(children_field(child, bank));
        }
        p = p.offset(WORD);
    }
    while at.value() != end.value() {
        let child = at.load_plain::<Address>();
        ahead_fetch(at, end, bank);
        if child.is_null() {
            at = at.offset(WORD);
            continue;
        }
        counts.0 += 1;
        if !descend.is_null() && !descend_after(descend) && ask(descend_filter(descend), child) != 0 {
            at = at.offset(WORD);
            continue;
        }
        // C reads the place again at each use while X4's filters run.
        if ask(accept, at.load_plain::<Address>()) != 0 {
            push(out, at.load_plain::<Address>());
            counts.1 += 1;
        }
        if !descend.is_null()
            && descend_after(descend)
            && ask(descend_filter(descend), at.load_plain::<Address>()) != 0
        {
            at = at.offset(WORD);
            continue;
        }
        children_find(at.load_plain::<Address>(), out, accept, descend, bank, counts);
        at = at.offset(WORD);
    }
}
