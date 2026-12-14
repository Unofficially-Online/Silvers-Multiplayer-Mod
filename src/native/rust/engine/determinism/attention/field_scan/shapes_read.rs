//! X4's boundaries and shapes as the scan reads them: a shape's capsule or sphere, a boundary's kind by its
//! "contains" (C's fsc_shape_read, fsc_boundary, fsc_abs3).
#![allow(clippy::neg_cmp_op_on_partial_ord)] // C's `!(x <= m)` keeps a NaN
use core::mem::size_of;

use x4::Address;
use x4::data::spline_tube;

use super::c_api::SPHERE_RADIUS;
use super::c_api::{
    self, BOUNDARY_SHAPE, CAPSULE_B, CAPSULE_RADIUS, CONTAINS_SLOT, SHAPE_A, SHAPE_TEST_SLOT,
};
use super::types::boundary;

/// Bytes of one pointer of an X4 vtable or vector.
pub const POINTER_BYTES: usize = size_of::<usize>();
/// Bytes of one float of an X4 record.
pub const FLOAT_BYTES: usize = size_of::<f32>();

/// A shape as the gate bounds it: a capsule around the segment a..b (a sphere: a = b) of radius r.
pub struct Capsule {
    /// The axis' start.
    pub a: [f64; 3],
    /// The axis' end.
    pub b: [f64; 3],
    /// The radius.
    pub r: f64,
}

/// Entry `slot` of `object`'s vtable (C's `(*(void *const *const *)object)[slot]`; plain reads).
pub fn vtable_entry(object: Address, slot: usize) -> Address {
    object.load_plain::<Address>().offset(slot * POINTER_BYTES).load_plain::<Address>()
}

/// The float at `at` (C's fsc_f: a plain 4-byte read).
pub fn float_read(at: Address) -> f32 {
    at.load_plain::<f32>()
}

/// The capsule of a shape X4 asks through slot 1: a capsule (0x971440) or a sphere; None for another shape (C's
/// fsc_shape_read).
pub fn shape_read(shape: Address) -> Option<Capsule> {
    let test = vtable_entry(shape, SHAPE_TEST_SLOT);
    let mut a = [0.0f64; 3];
    let mut b = [0.0f64; 3];
    if test == c_api::sphere_test() {
        for i in 0..3 {
            let v = f64::from(float_read(shape.offset(SHAPE_A + i * FLOAT_BYTES)));
            a[i] = v;
            b[i] = v;
        }
        let r = f64::from(float_read(shape.offset(SPHERE_RADIUS)));
        return Some(Capsule { a, b, r });
    }
    if test != c_api::capsule_test() {
        return None;
    }
    for i in 0..3 {
        a[i] = f64::from(float_read(shape.offset(SHAPE_A + i * FLOAT_BYTES)));
        b[i] = f64::from(float_read(shape.offset(CAPSULE_B + i * FLOAT_BYTES)));
    }
    let r = f64::from(float_read(shape.offset(CAPSULE_RADIUS)));
    Some(Capsule { a, b, r })
}

/// A boundary's kind by its "contains" (slot 6): one shape of ours at +8, a box, a spline tube whose group of
/// capsules the gate reads, or another class (C's fsc_boundary; boundary::*).
pub fn boundary_read(object: Address) -> i32 {
    let contains = vtable_entry(object, CONTAINS_SLOT);
    if contains == c_api::tube_contains() {
        let group = object.offset(spline_tube::proposed::CAPSULE_GROUP);
        return if vtable_entry(group, SHAPE_TEST_SLOT) == c_api::group_test() {
            boundary::TUBE
        } else {
            boundary::OTHER
        };
    }
    if contains != c_api::shape_contains() {
        return boundary::OTHER;
    }
    let test = vtable_entry(object.offset(BOUNDARY_SHAPE), SHAPE_TEST_SLOT);
    if test == c_api::box_test() {
        boundary::BOX
    } else if test == c_api::sphere_test() || test == c_api::capsule_test() {
        boundary::SHAPE
    } else {
        boundary::OTHER
    }
}

/// The largest |v[i]|; a NaN stays (C's fsc_abs3: `!(x <= m)`).
pub fn abs3_compute(v: &[f64; 3]) -> f64 {
    let mut m = 0.0f64;
    for value in v {
        let x = value.abs();
        if !(x <= m) {
            m = x;
        }
    }
    m
}
