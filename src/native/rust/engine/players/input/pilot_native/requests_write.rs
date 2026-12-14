//! (6) The PlayerController's own velocity requests on the pathing workers: recorded and replaced by zero, then
//! written into this client's pilot record as fractions of the slot ship's Agent limits (the inverse of
//! pilot_target). 'native' mode only; FLOAT: C's operations, order and types.
use x4::Address;
use x4::c::c_int;
use x4::data::player_controller::proposed::LINEAR_REQUESTS;
use x4::math::fabsf;

use super::c_api;

/// The Agent limits each angular request is a fraction of: pitch, yaw, roll (C's `angular[3]`).
const ANGULAR_LIMITS: [usize; 3] = [6, 5, 7];
/// Every request of a tick seen: three angular and three linear axes (C's 63u).
const ALL_REQUESTS: u32 = 63;

/// One request of `object` (a sub-object of `controller`): recorded for this tick, then X4's own `original` asked
/// with zero; an axis outside 0..2 or a value that is not finite goes to `original` unchanged (pnat_request).
pub fn request(
    object: Address,
    value: f64,
    axis: c_int,
    controller: Address,
    original: impl FnOnce(f64) -> usize,
) -> usize {
    // 0 angular, 1 linear, as request_site.
    let group = u32::from(object == controller.offset(LINEAR_REQUESTS));
    c_api::count_request_call();
    if !(0..=2).contains(&axis) || !value.is_finite() {
        return original(value);
    }
    if c_api::request_tick() != c_api::issued() {
        c_api::set_request_tick(c_api::issued());
        c_api::set_request_mask(0);
    }
    let index = group * 3 + axis as u32;
    c_api::set_request_value(index, value as f32);
    c_api::set_request_mask(c_api::request_mask() | 1u32 << index);
    original(0.0)
}

/// `value` as a fraction of `limit`, 0 when the limit is not positive (pnat_fraction).
fn fraction(value: f32, limit: f32) -> f32 {
    if limit > 0.0 { value / limit } else { 0.0 }
}

/// Tick `tick`'s six requests into `record` (pilot_inputs' pilot_record) as fractions of the eight `limits`, the
/// record marked as carrying requests; false, the record untouched, unless all six were seen (pnat_request_record).
pub fn write_record(tick: u64, limits: &[f32], record: Address) -> bool {
    if c_api::request_tick() != tick || c_api::request_mask() != ALL_REQUESTS {
        return false;
    }
    for (a, limit) in ANGULAR_LIMITS.into_iter().enumerate() {
        c_api::set_record_q(record, 3 + a as u32, fraction(c_api::request_value(a as u32), limits[limit]));
    }
    c_api::set_record_q(record, 0, fraction(c_api::request_value(3), limits[3]));
    c_api::set_record_q(record, 1, fraction(c_api::request_value(4), limits[4]));
    let z = c_api::request_value(5);
    c_api::set_record_q(
        record,
        2,
        if z >= 0.0 { fraction(z, limits[0]) } else { fraction(z, fabsf(limits[2])) },
    );
    c_api::mark_record_requests(record);
    c_api::count_request_record();
    true
}
