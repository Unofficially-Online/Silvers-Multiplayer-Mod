//! Region 'sim': positions from the simulation's transform at the thread's game time instead of the published view
//! caches. The region pass's view point in its Cluster (C's rc_rsim_position, stub 59 of 0xeea8a0: X4's cached
//! answer compared, moves over 0.5 m counted, the largest kept for the status) and EffectField's squared distance of
//! the player object to a random point (C's rc_rsim_distance, stub 67: X4's answer still made, gaps over 1 m counted).
//! Simulation floats: the position is the region pass's view position, the distance decides an effect's spawn; f32 in
//! C's order, no fused multiply-add. Region pass thread / the thread running EffectField::vfunc10.
use x4::Address;
use x4::c::Opaque;
use x4::math::{fabsf, sqrtf};

use super::c_api::{call_native_distance, call_native_position, call_native_position_local, stub_count};
use super::slots_locate::manager_camera;
use super::state::STATE;
use super::transform_get::{thread_time, transform_in};
use super::types::{RSIM_EFFECT_CALL, RSIM_POSITION_CALL};
use super::world_watch::standin;

/// The largest move noted for a NaN distance (C's 3.0e38f).
const MOVED_NAN: f32 = 3.0e38;

/// X4's position answer as its callers hold it: 16-byte aligned (C's __declspec(align(16)) float[4]).
#[repr(C, align(16))]
pub struct Position {
    /// x, y, z, w.
    pub v: [f32; 4],
}

/// The region pass's view point in `cluster` into `out` (translation, w 0); X4's answer without 'sim'.
pub fn position(unused: Opaque, out: Address, cluster: Address) -> Address {
    stub_count(RSIM_POSITION_CALL);
    let view = STATE.rsim_object.get();
    if STATE.rsim.get() == 0 || cluster.is_null() || view.is_null() || standin(manager_camera()).is_null() {
        return call_native_position(unused, out, cluster);
    }
    let m = transform_in(view, thread_time(), cluster).m;
    if STATE.rsim_view.get().is_null() {
        let mut cached = Position { v: [0.0; 4] };
        call_native_position_local(unused, &mut cached, cluster);
        let (dx, dy, dz) = (cached.v[0] - m[0], cached.v[1] - m[1], cached.v[2] - m[2]);
        let d = sqrtf(dx * dx + dy * dy + dz * dz);
        if d.is_nan() || d > 0.5 {
            STATE.rsim_moved.fetch_add(1, x4::Ordering::SeqCst);
        }
        if d > STATE.rsim_max.get() || d.is_nan() {
            STATE.rsim_max.set(if d.is_nan() { MOVED_NAN } else { d });
        }
    }
    out.store_plain([m[0], m[1], m[2], 0.0f32]);
    out
}

/// The squared distance of `object` to `point` in `space` from the simulation (`flag` 1, `f` 0); else X4's.
pub fn distance(object: Address, point: Address, space: Address, flag: u32, e: u64, f: f32) -> f32 {
    stub_count(RSIM_EFFECT_CALL);
    if STATE.rsim.get() == 0
        || object.is_null()
        || point.is_null()
        || space.is_null()
        || flag != 1
        || f != 0.0
        || standin(manager_camera()).is_null()
    {
        return call_native_distance(object, point, space, flag, e, f);
    }
    let m = transform_in(object, thread_time(), space).m;
    let p = point.load_plain::<[f32; 3]>();
    let (dx, dy, dz) = (m[0] - p[0], m[1] - p[1], m[2] - p[2]);
    let d = dx * dx + dy * dy + dz * dz;
    let cached = call_native_distance(object, point, space, flag, e, f);
    let gap = sqrtf(fabsf(d)) - sqrtf(fabsf(cached));
    if gap.is_nan() || fabsf(gap) > 1.0 {
        STATE.rsim_effects.fetch_add(1, x4::Ordering::SeqCst);
    }
    d
}
