//! The squared distance between two objects in a Sector at a game time, from the simulation's transforms (C's two
//! rc_gtr calls and the sum of squares in rc_xs_distance and rc_probe_crystal). A simulation float: X4 picks a ship's
//! detail level and the Crystal pass's work from it; f32 in C's order, no contraction.
use x4::Address;

use super::super::transform_get::transform_in;

/// `point`'s squared distance to `object`, both in `sector` at `now` (the point's transform asked first, as C).
pub fn distance_squared(point: Address, object: Address, now: f64, sector: Address) -> f32 {
    let a = transform_in(point, now, sector).m;
    let b = transform_in(object, now, sector).m;
    let (dx, dy, dz) = (a[0] - b[0], a[1] - b[1], a[2] - b[2]);
    dx * dx + dy * dy + dz * dz
}

/// The parent's Sector of `object` (+0x70, a plain load as C), NULL for a NULL object (C's
/// `object ? rc_shape_sector(*(object + 0x70)) : NULL`).
pub fn object_sector(object: Address) -> Address {
    if object.is_null() {
        return Address::NULL;
    }
    let parent = Address::new(object.offset(x4::data::component::PARENT.offset).load_plain::<usize>());
    super::super::shape::shape_interval_compute::shape_sector(parent)
}
