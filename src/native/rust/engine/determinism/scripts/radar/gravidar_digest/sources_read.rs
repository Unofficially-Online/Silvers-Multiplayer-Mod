//! The Gravidar's pending source lists (components the radar adds or removes).
use x4::Address;

use super::changes_log::mix;
use super::state::{NODE_CAP, STATE};
use super::units_read::component_key;

/// One pending list (`which`: 0 active sources, 1 removed sources): keys of its components into the sums. false:
/// the vector or a pointer is unreadable, or the list is too long.
pub fn sources_read(at: Address, which: usize) -> bool {
    let Some(bounds) = at.read::<[usize; 2]>() else { return false };
    let size = size_of::<u64>();
    if bounds[1] < bounds[0]
        || (bounds[1] - bounds[0]) & (size - 1) != 0
        || (bounds[1] - bounds[0]) / size > NODE_CAP
    {
        return false;
    }
    let mut p = bounds[0];
    while p < bounds[1] {
        let Some(component) = Address::new(p).read::<Address>() else { return false };
        let (key, _) = component_key(Some(component));
        if key == 0 {
            STATE.active_unmapped.set_at(which, STATE.active_unmapped.at(which).wrapping_add(1));
            p += size;
            continue;
        }
        STATE.active_digest.set_at(which, STATE.active_digest.at(which).wrapping_add(mix(key)));
        STATE.active.set_at(which, STATE.active.at(which).wrapping_add(1));
        p += size;
    }
    true
}
