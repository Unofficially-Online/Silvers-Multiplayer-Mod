//! region_sim: a cell zone's sector and removal tests from the simulation (C's rc_rsim_zone_sector and
//! rc_rsim_zone_kept, called by the two jump thunks of region_sim.h at 0xee799f and 0xee7df4). An entry's generation
//! tests its zone through the zone's published view cache, which follows what a client draws; with 'sim' on and a
//! stand-in set the answer is the zone's live Sector (determinism/navigation/tempzone_order's tz_live_sector), and
//! where X4's answer would have differed it is counted. Region pass thread.
use x4::data::component;
use x4::{Address, Ordering};

use super::c_api::live_sector;
use super::region_ancestors_resolve::{cached_ancestor, view_bank};
use super::slots_locate::manager_camera;
use super::state::STATE;
use super::world_watch::standin;

/// Sector test: the thunk takes X4's own test.
pub const X4_TEST: usize = 0;
/// Sector test: the zone is not attached (untested).
pub const UNTESTED: usize = 1;
/// Removal test: the thunk takes X4's own test.
pub const KEPT_X4: u32 = 0;
/// Removal test: the generation goes on (attached).
pub const KEPT_ON: u32 = 1;
/// Removal test: the zone was left (not attached).
pub const KEPT_LEFT: u32 = 2;

/// The zone's flags word of the calling thread's view bank (guarded; 0 unreadable).
fn zone_view(zone: Address) -> u32 {
    let at = component::VIEW_BANK_FLAGS + view_bank() as usize * component::VIEW_CACHE_STRIDE;
    zone.offset(at).read::<u32>().unwrap_or(0)
}

/// 'sim' with a stand-in set: the thunks answer.
fn simulated(zone: Address) -> bool {
    STATE.rsim.get() != 0 && !zone.is_null() && !standin(manager_camera()).is_null()
}

/// The sector test: X4_TEST, UNTESTED, or the zone's live Sector.
pub fn zone_sector(zone: Address) -> usize {
    STATE.rsim_zone_calls.fetch_add(1, Ordering::SeqCst);
    if !simulated(zone) {
        return X4_TEST;
    }
    let live = live_sector(zone);
    let tested = zone_view(zone) & component::proposed::VIEW_FLAG_ACTIVE != 0;
    if tested == live.is_null() || (tested && cached_ancestor(zone, component::CLASS_SECTOR, false) != live) {
        STATE.rsim_zones.fetch_add(1, Ordering::SeqCst);
    }
    if live.is_null() { UNTESTED } else { live.value() }
}

/// The removal test: X4_TEST, KEPT_ON or KEPT_LEFT.
pub fn zone_kept(zone: Address) -> u32 {
    STATE.rsim_zone_calls.fetch_add(1, Ordering::SeqCst);
    if !simulated(zone) {
        return KEPT_X4;
    }
    let live = !live_sector(zone).is_null();
    if (zone_view(zone) & component::proposed::VIEW_FLAG_REMOVED != 0) == live {
        STATE.rsim_zones.fetch_add(1, Ordering::SeqCst);
    }
    if live { KEPT_ON } else { KEPT_LEFT }
}
