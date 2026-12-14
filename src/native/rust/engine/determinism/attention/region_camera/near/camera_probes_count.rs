//! camera_probe (C's rc_probe_note, rc_probe_crystal, rc_probe_walk, rc_probe_vector, rc_probe_zone921): thirteen
//! camera calls counted by site and thread class and passed to X4 (the highway scene's anchor walks, the boosters,
//! Zone::vfunc921's GetOffset), but the Crystal pass's camera distance (site 0), answered from the view points latched
//! in the object's Sector once there are any (a simulation float). X4's simulation and worker threads; objects live in
//! the native caller (plain loads, as C).
use x4::c::Opaque;
use x4::{Address, Ordering};

use super::super::c_api::{
    call_probe_distance, call_probe_offset, call_probe_vector, call_probe_walk, probe_count, stub_count,
};
use super::super::shape::thread_class_get::thread_class;
use super::super::state::STATE;
use super::super::transform_get::thread_time;
use super::super::types::{PROBE_CALL, STANDINS};
use super::points_distance_find::{distance_squared, object_sector};

/// The Crystal pass's site (stub PROBE_CALL).
const CRYSTAL_SITE: u32 = 0;
/// The Zone::vfunc921 GetOffset site (stub PROBE_CALL + 12).
const ZONE921_SITE: u32 = 12;
/// The answer without a view point in the object's Sector (squared metres; C's 3.0e38f).
const NO_VIEW: f32 = 3.0e38;
/// Beyond this squared distance a Crystal answer counts as far (a counter only).
const FAR: f32 = 9.0e6;

/// One call at probe site `k`: its stub's call count and its count by the calling thread's class.
fn probe_note(k: u32) {
    stub_count(PROBE_CALL + k);
    probe_count(k, thread_class());
}

/// The Crystal pass's camera distance of `object` (site 0): the smallest squared distance to a view point latched in
/// its Sector (3.0e38 without one); X4's (with `camera`) before the first latch.
pub fn crystal(object: Address, camera: Opaque) -> f32 {
    probe_note(CRYSTAL_SITE);
    let count = STATE.shape_count.load(Ordering::SeqCst);
    let d = if count < 0 {
        call_probe_distance(PROBE_CALL + CRYSTAL_SITE, object, camera)
    } else {
        let sector = object_sector(object);
        let now = thread_time();
        let mut best = -1.0f32;
        let mut i = 0;
        while !sector.is_null() && i < count && i < STANDINS as i32 {
            let point = STATE.shape_points.at(i as usize).value();
            if point != 0 && STATE.shape_sectors.at(i as usize).value() == sector.value() {
                let e = distance_squared(Address::new(point), object, now, sector);
                if best < 0.0 || e < best {
                    best = e;
                }
            }
            i += 1;
        }
        if best < 0.0 { NO_VIEW } else { best }
    };
    if d > FAR {
        STATE.probe_crystal_far.fetch_add(1, Ordering::SeqCst);
    }
    d
}

/// A highway scene anchor walk at site `k` (1..9), counted and passed to X4. Returns X4's answer.
pub fn walk(k: u32, unused: Opaque, out: Address) -> Address {
    probe_note(k);
    call_probe_walk(PROBE_CALL + k, unused, out)
}

/// A booster's vector call at site `k` (10, 11), counted and passed to X4. Returns X4's answer.
pub fn vector(k: u32, a: Opaque, out: Address, camera: Opaque) -> Opaque {
    probe_note(k);
    call_probe_vector(PROBE_CALL + k, a, out, camera)
}

/// Zone::vfunc921's GetOffset (site 12), counted and passed to X4. Returns X4's answer.
pub fn zone921(camera: Opaque, out: Address, time: f64, frame: Opaque) -> Opaque {
    probe_note(ZONE921_SITE);
    call_probe_offset(PROBE_CALL + ZONE921_SITE, camera, out, time, frame)
}
