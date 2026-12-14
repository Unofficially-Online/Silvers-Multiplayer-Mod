//! Measure objects appearing near the last simulated position of a ship that disappeared.
use super::c_api;
use super::state::STATE;
use super::types::{GRAVES, Item, Ship};

/// Record a loss only if the previous tick's runtime ID no longer resolves to the same object.
pub fn release(ship: &Ship) {
    if ship.tick.get().wrapping_add(1) == c_api::issued() && c_api::live(ship.id.get()) != ship.object.get() {
        let grave = &STATE.graves[STATE.died.get() as usize % GRAVES];
        STATE.died.bump();
        grave.tick.set(c_api::issued());
        grave.parent.set(ship.parent.get());
        grave.at.set(ship.at.get());
    }
    ship.id.set(0);
}

/// Count the first matching grave even if the fixed table of object kinds is already full.
pub fn observe(item: &Item) {
    for grave in &STATE.graves {
        if grave.tick.get() == 0
            || c_api::issued() > grave.tick.get().wrapping_add(4)
            || grave.parent.get() != item.parent.get()
        {
            continue;
        }
        let delta = core::array::from_fn(|i| f64::from(item.pose.at(i)) - grave.at.at(i));
        let distance = c_api::norm(&delta);
        if distance < 300.0 {
            let vt = c_api::vtable(item.object.get());
            for kind in &STATE.kinds {
                if kind.count.get() == 0 || kind.vt.get() == vt {
                    kind.vt.set(vt);
                    kind.count.bump();
                    kind.away.set(distance);
                    break;
                }
            }
            return;
        }
    }
}
