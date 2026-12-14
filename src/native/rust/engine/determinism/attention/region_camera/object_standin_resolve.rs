//! The policy's stand-in for an object (C's rc_object_k, rc_object_two, rc_k_cluster_of): the stand-in whose view
//! point is in the object's Sector. Asked on X4's pass threads by the policy thunks and the traffic hooks for every
//! object they place: the hot path. The object is live in X4's caller, which walks the same fields itself, so its
//! parents are read by plain loads as C reads them. One deviation: IsClass's vtable pointer is read guarded (the
//! core's is_class_fn_live), so an unreadable object answers 0 where C's plain load would fault.
use x4::data::{component, traffic_object};
use x4::{Address, Ordering};

use super::c_api::{class_test, vp2_cluster, vp2_sector};
use super::standin_answers_get::two_sectors;
use super::state::STATE;
use super::types::{STANDINS, object};

/// Parents walked up to the Sector before the walk gives up.
const SECTOR_DEPTH: u32 = 17;

/// Where the walk starts: the object, or for a mass traffic object its zone (+0x108, else +0x100).
pub fn walk_start(object: Address, kind: u32) -> Address {
    if kind != object::R12_TRAFFIC {
        return object;
    }
    let zone = object.offset(traffic_object::proposed::ZONE).load_plain::<usize>();
    if zone != 0 {
        Address::new(zone)
    } else {
        Address::new(object.offset(traffic_object::proposed::ZONE_FALLBACK).load_plain::<usize>())
    }
}

/// The stand-in for the object's Sector: 1 view point 2's, 2..7 a further one's, 0 view point 1's (or none).
pub fn object_k(object: Address, kind: u32) -> i32 {
    if object.is_null() || !two_sectors() {
        return 0;
    }
    let mut at = walk_start(object, kind);
    let vp2 = vp2_sector().value();
    let more = STATE.more.load(Ordering::Relaxed);
    let mut depth = 0;
    while !at.is_null() && depth < SECTOR_DEPTH {
        let Some(is_class) = at.component().and_then(|c| c.is_class_fn_live()) else {
            return 0;
        };
        if class_test(is_class, at, component::CLASS_SECTOR) {
            return sector_standin(at.value(), vp2, more);
        }
        at = Address::new(at.offset(component::PARENT.offset).load_plain::<usize>());
        depth += 1;
    }
    0
}

/// The stand-in whose Sector is `sector`: 1 view point 2's, k for a further one's below 2 + `more`, else 0.
fn sector_standin(sector: usize, vp2: usize, more: i32) -> i32 {
    if sector == vp2 {
        return 1;
    }
    let mut k = 2;
    while k < 2 + more && k < STANDINS as i32 {
        if sector == STATE.k_sector.at(k as usize).value() {
            return k;
        }
        k += 1;
    }
    0
}

/// The object is served by a stand-in other than view point 1's.
pub fn object_two(object: Address, kind: u32) -> bool {
    object_k(object, kind) != 0
}

/// Stand-in k's Cluster: view point 2's for 1, stand-in k's below STANDINS, NULL beyond.
pub fn k_cluster_of(k: u32) -> Address {
    if k == 1 {
        return Address::new(vp2_cluster().value());
    }
    if (k as usize) < STANDINS { Address::new(STATE.k_cluster.at(k as usize).value()) } else { Address::NULL }
}
