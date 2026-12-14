//! Select moving ships and fade their lead near the limit of the player's view.
use x4::Address;

use super::c_api::{self, PILOT_SLOTS};
use super::types::{FAR, Item, NEAR, REST};
use super::x4_needs;

/// Select the player's object only for a valid one-based slot.
pub fn player() -> Option<usize> {
    if c_api::slot() < 1 || c_api::slot() > PILOT_SLOTS {
        return None;
    }
    let object = c_api::pilot(c_api::slot() - 1);
    if object.is_null() {
        return None;
    }
    usize::try_from(c_api::lookup(c_api::generation(), object)).ok()
}

/// Only new predictions need the movement, zone and ship tests.
pub fn candidate(item: &Item) -> bool {
    if item.ahead.get() != 0 {
        return true;
    }
    if item.moved.get() == 0
        || item.other.get() != 0
        || item.parent.get() != c_api::zone()
        || c_api::norm(&item.dp.get()) < REST
    {
        return false;
    }
    if x4_needs::is_ship(c_api::vtable(item.object.get())) {
        return true;
    }
    item.other.set(1);
    false
}

/// Pilots and the camera's chain already have their own display correction.
fn excluded(object: Address) -> bool {
    let mut pilot = 0;
    while pilot < c_api::pilot_count() && pilot < PILOT_SLOTS {
        if c_api::pilot(pilot) == object {
            return true;
        }
        pilot += 1;
    }
    let mut index = 1;
    while c_api::camera_valid() != 0 && u64::from(index) < c_api::camera_count() {
        if c_api::camera_key(index) == object {
            return true;
        }
        index += 1;
    }
    false
}

/// The distance is meaningful only when the two poses share a parent.
pub fn fade(item: &Item, player: Option<&Item>) -> Option<f64> {
    if excluded(item.object.get()) {
        return None;
    }
    let Some(player) = player.filter(|p| p.parent.get() == item.parent.get()) else {
        return Some(1.0);
    };
    let delta = core::array::from_fn(|i| f64::from(item.pose.at(i)) - f64::from(player.pose.at(i)));
    let distance = c_api::norm(&delta);
    let fade = if distance < NEAR { 1.0 } else { (FAR - distance) / (FAR - NEAR) };
    (fade > 0.0).then_some(fade)
}
