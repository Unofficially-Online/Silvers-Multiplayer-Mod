//! Discoveries: after X4's recompute of a view point's ship at each re-parent, a ship of a player's own faction makes
//! its zone, sector and cluster known to that faction by X4's own SetKnown (SIMULATION-AFFECTING: knowledge is
//! simulation state, the same on every PC).
use x4::c::Opaque;
use x4::data::{class_id, component};
use x4::{Address, Ordering};

use super::answers_resolve::{pool_faction, true_player};
use super::c_api;
use super::state::STATE;
use super::types::DISCOVER_DEPTH;

/// The spaces a ship's faction discovers, in C's order: zone, sector, cluster.
const SPACES: [u32; 3] =
    [component::proposed::CLASS_ZONE, component::CLASS_SECTOR, class_id::proposed::CLUSTER];

/// The zone, sector and cluster above `object`, known to its owner when that is a player's own faction
/// (fpres_discover; view points' view_after_connect).
pub fn discover(object: Opaque) {
    if !STATE.armed.is_set() || !STATE.discover_on.is_set() || object.is_null() {
        return;
    }
    let owner = c_api::owner_of(object);
    let player = true_player();
    if owner.is_null() || owner.value() == player.value() || !pool_faction(owner) {
        return;
    }
    let Some(first) = Address::new(object.value()).offset(component::PARENT.offset).read::<u64>() else {
        return;
    };
    let mut a = Address::new(first as usize);
    let (mut depth, mut found) = (0, 0);
    while !a.is_null() && depth < DISCOVER_DEPTH && found < 3 {
        let vtable = Address::new(a.load_plain::<usize>());
        for class in SPACES {
            if c_api::is_class(vtable, a, class) != 0 {
                if let Some(test) = STATE.set_known_test.get() {
                    c_api::set_known_by_test(test, a, owner);
                } else {
                    c_api::set_known(vtable, a, owner);
                }
                STATE.discovered.fetch_add(1, Ordering::SeqCst);
                found += 1;
                break;
            }
        }
        match a.offset(component::PARENT.offset).read::<u64>() {
            Some(next) => a = Address::new(next as usize),
            None => break,
        }
        depth += 1;
    }
}
