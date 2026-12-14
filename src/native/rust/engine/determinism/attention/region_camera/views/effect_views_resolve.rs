//! effect_views (C's rc_ev_distance, entered from rc_ev_entry at stub 67 in EffectField::vfunc10): with region 'sim'
//! X4 asks only its player whether it is near the point it drew; here the nearest latched view point in the region's
//! cluster wins (strict <: ties keep the lower index, or region_sim's answer) by its simulation transform, and its
//! Sector goes back through `sector` (rbx), so the effect is made where that player is. Simulation threads.
use x4::data::{class_id, component};
use x4::{Address, Ordering};

use super::super::ancestors_find::ancestor;
use super::super::c_api::{view_count, view_latched};
use super::super::fill::view_points_get::view_point;
use super::super::region_position_get;
use super::super::slots_locate::manager_camera;
use super::super::state::STATE;
use super::super::transform_get::{thread_time, transform_in};
use super::super::types::STANDINS;
use super::super::world_watch::standin;

/// The squared distance EffectField::vfunc10 tests (region_sim's), or a nearer latched view point's, whose Sector
/// is then written to `sector`.
pub fn distance(
    object: Address,
    point: Address,
    space: Address,
    flag: u32,
    e: u64,
    f: f32,
    sector: Address,
) -> f32 {
    let mut best = region_position_get::distance(object, point, space, flag, e, f);
    if STATE.effect_views.get() == 0
        || STATE.rsim.get() == 0
        || sector.is_null()
        || point.is_null()
        || space.is_null()
        || flag != 1
        || f != 0.0
        || standin(manager_camera()).is_null()
        || view_latched() == 0
    {
        return best;
    }
    STATE.ev_calls.fetch_add(1, Ordering::SeqCst);
    let cluster = ancestor(space, class_id::proposed::CLUSTER);
    if cluster.is_null() {
        return best;
    }
    let mut chosen = Address::NULL;
    let mut i = 1;
    while i < view_count() && (i as usize) < STANDINS {
        let p = view_point(i);
        i += 1;
        if p.is_null() || ancestor(p, class_id::proposed::CLUSTER) != cluster {
            continue;
        }
        let s = ancestor(p, component::CLASS_SECTOR);
        if s.is_null() {
            continue;
        }
        let m = transform_in(p, thread_time(), space).m;
        let at = point.load_plain::<[f32; 3]>();
        let (dx, dy, dz) = (m[0] - at[0], m[1] - at[1], m[2] - at[2]);
        let d = dx * dx + dy * dy + dz * dz;
        if d < best {
            best = d;
            chosen = s;
        }
    }
    if !chosen.is_null() {
        sector.store_plain(chosen.value());
        STATE.ev_moved.fetch_add(1, Ordering::SeqCst);
    }
    best
}
