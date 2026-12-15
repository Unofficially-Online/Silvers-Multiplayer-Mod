//! Fixture lookup and registration. Only a pointer and its matching runtime ID identify the same gun.
use x4::Address;
use x4::c::Opaque;
use x4::data::{component, missile_launcher, weapon};
use x4::image;

use super::c_api::{self, Gun};
use super::types::{ACTORS, SLOTS};

/// Walk up to sixteen ancestors, reading the ID even when the pointer differs from the ship.
fn under_ship(mut entity: Address, actor: u32) -> bool {
    for _ in 0..16 {
        if entity.is_null() {
            break;
        }
        let Some(id) = entity.offset(component::RUNTIME_ID.offset).read::<u64>() else {
            break;
        };
        if entity == c_api::actor_component(actor) && id == c_api::actor_id(actor) {
            return true;
        }
        let Some(parent) = entity.offset(component::PARENT.offset).read::<Address>() else {
            break;
        };
        if parent == entity {
            break;
        }
        entity = parent;
    }
    false
}

/// The guarded vtable read precedes both the ID check and the parent walk.
fn matches(object: Address, id: u64, actor: u32) -> bool {
    let Some(table) = object.read::<Address>() else {
        return false;
    };
    (table == image::address(weapon::global::VTABLE.rva)
        || table == image::address(missile_launcher::global::VTABLE.rva))
        && object.offset(component::RUNTIME_ID.offset).read::<u64>() == Some(id)
        && under_ship(object, actor)
}

/// Scan the table in actor order, visiting each upgrade slot in order.
fn find(object: Opaque, check_id: bool) -> Option<(Gun, u32, u32)> {
    for actor in 0..ACTORS {
        for slot in 0..SLOTS {
            let gun = c_api::sample(actor, slot);
            if gun.fields().object.get() != object {
                continue;
            }
            if check_id {
                let at = Address::new(object.value()).offset(component::RUNTIME_ID.offset);
                if at.load_plain::<u64>() != gun.fields().id.get() {
                    continue;
                }
            }
            return Some((gun, actor as u32 + 1, slot as u32 + 1));
        }
    }
    None
}

/// Find a Move's gun only if the object's current ID still matches.
pub fn registered(object: Opaque) -> Option<(Gun, u32, u32)> {
    super::move_index::registered(object, || find(object, true))
}

/// Accept a repeated registration in the same slot but never a second slot for the same object.
pub fn register(object: Opaque, id: u64, actor: u32, slot: u32) -> bool {
    if c_api::actor_ship(actor) == 0 || !(1..=SLOTS as u32).contains(&slot) || id == 0 {
        return false;
    }
    if !matches(Address::new(object.value()), id, actor) {
        return false;
    }
    let gun = c_api::sample(actor as usize - 1, slot as usize - 1);
    let sample = gun.fields();
    if !sample.object.get().is_null() {
        return sample.object.get() == object && sample.id.get() == id;
    }
    if find(object, false).is_some() {
        return false;
    }
    sample.object.set(object);
    sample.id.set(id);
    super::move_index::added((actor as usize - 1) * SLOTS + slot as usize - 1);
    c_api::count_registration();
    true
}
