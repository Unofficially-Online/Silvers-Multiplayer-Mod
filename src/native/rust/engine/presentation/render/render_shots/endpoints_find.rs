//! Associate a sample with the displayed ships on either end and measure residual display error.
use x4::Address;

use super::state::STATE;
use super::types::{AHEAD_SHIPS, BEND_FAR, Item, PILOT_SLOTS, Vector};
use super::{c_api, leads_compute, x4_needs};

/// Walk from the source through at most six components, including the last parent read on a miss.
fn source<T>(object: Address, mut select: impl FnMut(Address) -> Option<T>) -> Option<T> {
    let mut at = c_api::pointer(object.offset(x4_needs::SOURCE))?;
    for _ in 0..6 {
        if at.is_null() {
            break;
        }
        if let Some(value) = select(at) {
            return Some(value);
        }
        at = c_api::pointer(at.offset(x4_needs::PARENT))?;
    }
    None
}

/// Check pilot ownership before walking the source chain again for an ahead entry.
pub fn first(item: &Item, object: Address) {
    let own = source(object, |at| {
        let mut j = 0;
        while j < c_api::pilot_count() && j < PILOT_SLOTS as u32 {
            if !c_api::pilot(j).is_null() && c_api::pilot(j) == at {
                return Some(j + 1);
            }
            j += 1;
        }
        None
    });
    item.own.set(own.unwrap_or(0));
    if item.own.get() != 0 || c_api::ahead_count() == 0 {
        return;
    }
    let _ = source(object, |at| {
        let entry = c_api::display_item(at)?;
        if entry.ahead.get() == 0 {
            return None;
        }
        item.from.set(entry.ahead.get());
        item.from_id.set(entry.id.get());
        Some(())
    });
}

/// The forward time of closest approach and squared relative speed in the simulation samples.
fn closest(relative: &Vector, velocity: &Vector, stationary: f64) -> (f64, f64) {
    let speed2 = c_api::dot(velocity, velocity);
    let time = if speed2 > 1e-6 { -c_api::dot(relative, velocity) / speed2 } else { stationary };
    (time, speed2)
}

/// Pick the closest displayed endpoint once, keeping the earlier place on ties.
pub fn destination(item: &Item) {
    item.aimed.set(1);
    STATE.aims.bump();
    let mut best = BEND_FAR * BEND_FAR;
    for i in 0..AHEAD_SHIPS {
        let ship = c_api::ahead_ship(i);
        if ship.id.get() == 0
            || ship.tick.get() != c_api::issued()
            || ship.parent.get() != item.zone.get()
            || i + 1 == usize::from(item.from.get())
        {
            continue;
        }
        let mut relative = [0.0; 3];
        let mut velocity = [0.0; 3];
        for j in 0..3 {
            relative[j] = f64::from(item.pose.at(j)) - ship.at.at(j);
            velocity[j] = item.dp.at(j) - ship.step.at(j);
        }
        let (time, speed2) = closest(&relative, &velocity, 0.0);
        if time > 0.0 {
            let distance2 = c_api::dot(&relative, &relative) - time * time * speed2;
            if distance2 < best {
                best = distance2;
                item.to.set((i + 1) as u16);
                item.to_id.set(ship.id.get());
            }
        }
    }
    STATE.aimed.set(STATE.aimed.get().wrapping_add(u64::from(item.to.get() != 0)));
}

/// Measure vanished samples against their prior endpoints without changing the current display.
pub fn ends(items: &[Item]) {
    for item in items {
        if item.seen.get() != 0 || item.motion.get() == 0 {
            continue;
        }
        let Some(ship) = c_api::ahead_at(item.to.get(), item.to_id.get()) else {
            continue;
        };
        if item.tick.get().wrapping_add(1) != c_api::issued() {
            continue;
        }
        let mut relative = [0.0; 3];
        let mut velocity = [0.0; 3];
        for j in 0..3 {
            relative[j] = f64::from(item.pose.at(j)) - (ship.at.at(j) - ship.step.at(j));
            velocity[j] = item.dp.at(j) - ship.step.at(j);
        }
        let (time, speed2) = closest(&relative, &velocity, -1.0);
        if !(0.0..=1.5).contains(&time) {
            continue;
        }
        let distance2 = c_api::dot(&relative, &relative) - time * time * speed2;
        if distance2 > 60.0 * 60.0 {
            continue;
        }
        let lead = c_api::norm(&c_api::ahead_lead(ship, 0.0, 1.0));
        let age = item.tick.get().wrapping_sub(item.first.get()) as f64 + time;
        let error = lead * (1.0 - leads_compute::weight(&relative, &velocity, age - time, lead));
        STATE.hits.bump();
        STATE.hit_sum.set(STATE.hit_sum.get() + error);
        STATE.hit_lead.set(STATE.hit_lead.get() + lead);
        if error > STATE.hit_max.get() {
            STATE.hit_max.set(error);
        }
    }
}
