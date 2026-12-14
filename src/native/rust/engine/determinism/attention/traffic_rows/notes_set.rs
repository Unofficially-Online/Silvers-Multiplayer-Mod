//! The saver's last observation per network. Only the zone key and the object's ordinal cross the wire.
use x4::Address;
use x4::data::mass_traffic_object::proposed::ON;

use super::c_api as c;
use super::networks_read::Objects;
use super::types::{HASH_FACTOR, NOTES};
use super::x4_needs;

/// Tests can supply keys even for zones without a readable runtime ID.
pub fn zone_key(zone: Address) -> u64 {
    if let Some(key) = c::test_key() {
        return key(zone);
    }
    if zone.is_null() {
        return 0;
    }
    let Some(runtime) = x4_needs::runtime(zone).filter(|id| *id != 0) else {
        return 0;
    };
    let mut class = 0;
    c::identity(runtime, &mut class)
}

/// Read all objects before taking the lock, then store the current portable key under it.
pub fn observe(network: Address, zone: Address) {
    let objects = Objects::read(network);
    let entries = objects.entries();
    let mut mask = 0;
    for (i, object) in entries.iter().take(64).enumerate() {
        if object.offset(ON).read::<u8>().unwrap_or(0) != 0 {
            mask |= 1u64 << i;
        }
    }
    let count = if entries.len() > 64 { u32::MAX } else { entries.len() as u32 };
    let key = network.value();
    let first = ((key >> 4) as u32).wrapping_mul(HASH_FACTOR) as usize % NOTES;
    let full = c::active_lock.with_exclusive(|| {
        for probe in 0..NOTES {
            let index = (first + probe) % NOTES;
            let entry = c::note(index);
            if entry.used.get() != 0 && entry.network.get() != key {
                continue;
            }
            if entry.used.get() == 0 {
                entry.used.set(1);
                entry.network.set(key);
                c::note_count.set(c::note_count.get().wrapping_add(1));
            }
            let portable = zone_key(zone);
            c::note(index).zone.set(portable);
            c::note(index).count.set(count);
            c::note(index).mask.set(mask);
            return false;
        }
        true
    });
    if full {
        c::count_full();
    }
}
