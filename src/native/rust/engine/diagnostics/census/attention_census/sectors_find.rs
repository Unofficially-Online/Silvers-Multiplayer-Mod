//! The sector of a component: itself, or the first sector up its parents (a parent's answer is cached).
use x4::data::{component, sector};
use x4::{Address, image};

use super::state::{CACHE, SECTORS, STATE};

/// Hash multiplier of our own tables (golden ratio).
const HASH_MULTIPLIER: u64 = 0x9e37_79b9_7f4a_7c15;
/// Parents followed up from one component, at most.
const CHAIN_MAX: usize = 17;

/// A table slot for a key: the top bits of key * golden ratio, masked.
pub fn hash(key: u64, mask: u32) -> u32 {
    (key.wrapping_mul(HASH_MULTIPLIER) >> 40) as u32 & mask
}

/// The sector's index + 1 (0: none), a new entry when it is the first object of that sector.
fn sector_index(sector: Address) -> u32 {
    let mut h = hash(sector.value() as u64, SECTORS as u32 - 1);
    for _ in 0..SECTORS {
        let entry = STATE.sectors.at(h as usize);
        if entry.used != 0 && entry.sector == sector {
            return h + 1;
        }
        if entry.used == 0 {
            if STATE.sector_count.get() >= SECTORS as u32 / 2 {
                break;
            }
            let mut entry = entry;
            entry.used = 1;
            entry.sector = sector;
            STATE.sectors.set_at(h as usize, entry);
            STATE.sector_count.bump();
            // The runtime ID is read after the entry exists, as C does; unreadable: 0.
            let runtime = sector.component().and_then(|object| object.runtime_id()).unwrap_or(0);
            entry.runtime = runtime;
            STATE.sectors.set_at(h as usize, entry);
            return h + 1;
        }
        h = (h + 1) & (SECTORS as u32 - 1);
    }
    STATE.full.set_at(1, STATE.full.at(1).wrapping_add(1));
    0
}

/// The vtable that marks a sector: the test's, or X4's.
fn sector_vtable() -> usize {
    match STATE.sector_vtable.get() {
        0 => image::p(sector::global::VTABLE.rva) as usize,
        own => own,
    }
}

/// One failed read.
pub fn fault() {
    STATE.faults.set(STATE.faults.get().wrapping_add(1));
}

/// The object's sector index + 1: itself, or the first sector up its parents. A parent's answer is cached.
pub fn sector_of(object: Address, vtable: usize) -> u32 {
    let sector_vt = sector_vtable();
    if vtable == sector_vt {
        return sector_index(object);
    }
    let mut chain = [Address::NULL; CHAIN_MAX + 1];
    let mut chain_len = 0usize;
    let mut found = 0u32;
    let Some(mut parent) = object.offset(component::PARENT.offset).read::<Address>() else {
        fault();
        return 0;
    };
    while !parent.is_null() && chain_len < CHAIN_MAX {
        let h = hash(parent.value() as u64, CACHE as u32 - 1);
        let cached = STATE.cache.at(h as usize);
        if cached.parent == parent {
            found = cached.sector;
            break;
        }
        chain[chain_len] = parent;
        chain_len += 1;
        let Some(parent_vtable) = parent.read::<usize>() else {
            fault();
            break;
        };
        if parent_vtable == sector_vt {
            found = sector_index(parent);
            break;
        }
        let Some(up) = parent.offset(component::PARENT.offset).read::<Address>() else {
            fault();
            break;
        };
        parent = up;
    }
    for &seen in &chain[..chain_len] {
        let h = hash(seen.value() as u64, CACHE as u32 - 1);
        let mut entry = STATE.cache.at(h as usize);
        entry.parent = seen;
        entry.sector = found;
        STATE.cache.set_at(h as usize, entry);
    }
    found
}
