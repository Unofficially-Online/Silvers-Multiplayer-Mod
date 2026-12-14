//! The first of an object and its parents of a class (C's rc_ancestor). Asked by the region camera's parts and by
//! other modules (view_scenes, traffic_rows, body_look, gravidar_players) on any thread, for objects that may be
//! gone: the vtable, its IsClass entry and every parent are read guarded, the class test is called as C calls it.
use x4::Address;
use x4::data::component;

use super::c_api::class_test;

/// Objects tested (the object and its parents) before the walk gives up (C's `depth < 17`).
const DEPTH: u32 = 17;

/// The first of `object` and its parents (+0x70) for which X4's IsClass answers true for `class`; NULL when none
/// within DEPTH, or when a read fails (an unreadable vtable or entry, a NULL entry, an unreadable parent).
pub fn ancestor(object: Address, class: u32) -> Address {
    let mut at = object;
    let mut depth = 0;
    while !at.is_null() && depth < DEPTH {
        let Some(is_class) = at.component().and_then(|c| c.is_class_fn()) else {
            return Address::NULL;
        };
        if class_test(is_class, at, class) {
            return at;
        }
        let Some(parent) = at.offset(component::PARENT.offset).read::<usize>() else {
            return Address::NULL;
        };
        at = Address::new(parent);
        depth += 1;
    }
    Address::NULL
}
