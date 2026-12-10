//! The jobs' keys and the steering job's shape: FNV-1a over a route request's portable runtime ID and index, over
//! a steering job's inputs; the steering job's point distance and radius (C: scw_fnv, scw_route_key,
//! scw_steer_key, scw_steer_shape).
use x4::Address;
use x4::data::spline_request::proposed::{INDEX, RUNTIME_ID};
use x4::data::steering_path_job::proposed::{FROM, RADIUS, TO};

use super::c_api;
use super::types::{FNV_BASIS, FNV_PRIME};

/// The bytes of a steering job's two points (each x, y, z, w) from its first.
const POINTS: usize = 32;
/// The bytes of one point's x, y and z (the w lane is a copy, not an input).
const XYZ: usize = 12;
/// The second point within the points read.
const SECOND: usize = 16;
/// The radius and the flag byte after it.
const RADIUS_AND_FLAG: usize = 5;

/// FNV-1a of `data` from `hash` (C's scw_fnv).
pub fn fnv(hash: u64, data: &[u8]) -> u64 {
    let mut hash = hash;
    for byte in data {
        hash ^= u64::from(*byte);
        hash = hash.wrapping_mul(FNV_PRIME);
    }
    hash
}

/// A route request's key: its runtime ID as a portable key and its index; 0 unreadable (C's scw_route_key).
pub fn route_key(request: Address) -> u64 {
    if request.is_null() {
        return 0;
    }
    let Some(runtime) = request.offset(RUNTIME_ID).read::<u64>() else {
        return 0;
    };
    let Some(index) = request.offset(INDEX).read::<u32>() else {
        return 0;
    };
    let portable = if runtime != 0 { c_api::portable(runtime) } else { 0 };
    fnv(fnv(FNV_BASIS, &portable.to_le_bytes()), &index.to_le_bytes())
}

/// A steering job's key: x, y, z of each point, the radius and the flag; 0 unreadable (C's scw_steer_key).
pub fn steer_key(job: Address) -> u64 {
    if job.is_null() {
        return 0;
    }
    let mut points = [0u8; POINTS];
    let mut radius = [0u8; RADIUS_AND_FLAG];
    if !job.offset(FROM).read_into(&mut points) || !job.offset(RADIUS).read_into(&mut radius) {
        return 0;
    }
    fnv(fnv(fnv(FNV_BASIS, &points[..XYZ]), &points[SECOND..SECOND + XYZ]), &radius)
}

/// A steering job's two points' distance and its radius (the row's model inputs); None unreadable (C's
/// scw_steer_shape). Display only: the rows, never the simulation.
pub fn steer_shape(job: Address) -> Option<(f64, f64)> {
    if job.is_null() {
        return None;
    }
    let a = job.offset(FROM).read::<[f32; 3]>()?;
    let b = job.offset(TO).read::<[f32; 3]>()?;
    let r = job.offset(RADIUS).read::<f32>()?;
    let dx = f64::from(b[0]) - f64::from(a[0]);
    let dy = f64::from(b[1]) - f64::from(a[1]);
    let dz = f64::from(b[2]) - f64::from(a[2]);
    let distance = x4::math::sqrt(dx * dx + dy * dy + dz * dz);
    Some((distance, f64::from(r)))
}
