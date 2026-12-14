//! Reuse the previous step's places, release missing ships, then process the current display samples.
use x4::os;

use super::state::STATE;
use super::types::{Item, RAMP, SHIPS, Ship};
use super::{c_api, graves_count, motion_compute, session_arm, ships_filter};

/// Fade over thirty steps and clear carried places once the last prediction is switched off.
fn ramp(horizon: f64) -> bool {
    let direction = if c_api::on() != 0 && horizon > 0.0 { 1.0 } else { -1.0 };
    c_api::set_ramp(c_api::ramp() + direction / RAMP);
    if c_api::ramp() > 1.0 {
        c_api::set_ramp(1.0);
    }
    if c_api::ramp() <= 0.0 {
        c_api::set_ramp(0.0);
        if c_api::count() != 0 {
            session_arm::reset();
            let mut i = 0;
            while i < c_api::item_count() {
                c_api::clear_place(i);
                i += 1;
            }
        }
        return false;
    }
    true
}

/// Resolve a one-based item handle. Only this module assigns nonzero places.
fn index(item: &Item) -> Option<usize> {
    item.ahead.get().checked_sub(1).map(usize::from)
}

/// A copied place belongs to this item only while its ID still agrees.
fn retain(items: &[Item]) {
    STATE.seen.fill(0);
    for item in items {
        if let Some(i) = index(item)
            && c_api::ship(i).id.get() != item.id.get()
        {
            item.ahead.set(0);
        }
        if let Some(i) = index(item) {
            STATE.seen.set_at(i, 1);
        }
    }
    for i in 0..SHIPS {
        if STATE.seen.at(i) == 0 && c_api::ship(i).id.get() != 0 {
            graves_count::release(c_api::ship(i));
        }
    }
}

/// A ship leaving the displayed set gives up both its ID and its sample's handle.
fn forget(item: &Item) {
    if let Some(i) = index(item) {
        c_api::ship(i).id.set(0);
        item.ahead.set(0);
    }
}

/// Keep the forward-only search cursor, even when an earlier place becomes free.
fn assign(item: &Item, next: &mut usize) -> Option<&'static Ship> {
    if let Some(i) = index(item) {
        return Some(c_api::ship(i));
    }
    while *next < SHIPS && c_api::ship(*next).id.get() != 0 {
        *next += 1;
    }
    if *next >= SHIPS {
        STATE.full.bump();
        return None;
    }
    item.ahead.set((*next + 1) as u16);
    let ship = c_api::ship(*next);
    ship.tick.set(0);
    Some(ship)
}

/// Inspect fresh objects before filtering by motion so a stationary wreck can still be counted.
fn update(items: &[Item], player: Option<&Item>, horizon: f64) -> u32 {
    let mut next = 0;
    let mut count = 0;
    for item in items {
        if item.fresh.get() != 0 && STATE.died.get() != 0 {
            graves_count::observe(item);
        }
        if !ships_filter::candidate(item) {
            continue;
        }
        let Some(fade) = ships_filter::fade(item, player) else {
            forget(item);
            continue;
        };
        if let Some(ship) = assign(item, &mut next) {
            motion_compute::update(ship, item, horizon * c_api::ramp() * fade);
            count += 1;
        }
    }
    count
}

/// Update the table after the motion sample and time only the active pass.
pub fn step() {
    if c_api::armed() == 0 {
        return;
    }
    let horizon = session_arm::horizon();
    if !ramp(horizon) {
        return;
    }
    let start = os::performance_counter();
    let items = c_api::items();
    let player = ships_filter::player().map(|i| &items[i]);
    retain(items);
    let count = update(items, player, horizon);
    c_api::set_count(count);
    if count > STATE.count_max.get() {
        STATE.count_max.set(count);
    }
    STATE.steps.bump();
    STATE.drawn.set(STATE.drawn.get().wrapping_add(u64::from(count)));
    let elapsed = c_api::us(os::performance_counter().wrapping_sub(start));
    STATE.us_sum.set(STATE.us_sum.get().wrapping_add(elapsed));
    if elapsed > STATE.us_max.get() {
        STATE.us_max.set(elapsed);
    }
}
