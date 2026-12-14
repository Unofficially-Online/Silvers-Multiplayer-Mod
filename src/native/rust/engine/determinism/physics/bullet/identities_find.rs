//! Open-addressed registry. Pointers choose a bucket, while actor, slot and spawn determine the seed.
use x4::c::Opaque;
use x4::data::{bullet, component};
use x4::{Address, image, lockstep};

use super::super::weapon::types::SLOTS;
use super::c_api::{self, Parent, Track};
use super::events_write;
use super::types::CAPACITY;

/// Stop on a match before checking for a free entry, including a null key.
pub fn find(object: Opaque, insert: bool) -> Option<Track> {
    let mut index = lockstep::mix(object.value() as u64) as usize & (CAPACITY - 1);
    for _ in 0..CAPACITY {
        let track = c_api::track(index);
        if track.fields().object.get() == object {
            return Some(track);
        }
        if track.fields().object.get().is_null() {
            return insert.then_some(track);
        }
        index = (index + 1) & (CAPACITY - 1);
    }
    None
}

/// Verify the runtime ID before counting an unsupported type.
fn identity(object: Address) -> Option<u64> {
    let table = object.read::<Address>()?;
    let id = object.offset(component::RUNTIME_ID.offset).read::<u64>()?;
    if id == 0 {
        return None;
    }
    if table != image::address(bullet::global::VTABLE.rva) {
        c_api::count_unsupported();
        return None;
    }
    Some(id)
}

/// Give a new or reused address its next spawn number only after ruling out a duplicate birth.
pub fn register(object: Opaque, gun: Parent, actor: u32, slot: u32) -> bool {
    if object.is_null() || c_api::actor_ship(actor) == 0 || !(1..=SLOTS as u32).contains(&slot) {
        return false;
    }
    let Some(id) = identity(Address::new(object.value())) else {
        return false;
    };
    let Some(track) = find(object, true) else {
        return false;
    };
    let entry = track.fields();
    if !entry.object.get().is_null() && entry.id.get() == id {
        return false;
    }
    let spawn = gun.next_spawn();
    entry.object.set(object);
    entry.id.set(id);
    entry.spawn.set(spawn);
    entry.tick.set(0);
    entry.calls.set(0);
    entry.actor.set(actor);
    entry.slot.set(slot);
    c_api::count_created();
    let _ = events_write::append(track, 1);
    true
}
