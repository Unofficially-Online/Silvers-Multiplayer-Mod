//! Scan entries: the inputs of a contact against the scanner's, and the walk over the sector's entries.
use x4::data::{gravidar_scan_entry as entry_field, gravidar_zone_group as group_field};
use x4::{Address, math};

use super::c_api;
use super::sets_read::has;
use super::state::{
    CHUNK, EDGE, ENTRIES_MAX, ENTRY_BYTES, FOUND, GROUP_BYTES, Item, LIST, NO_ITEM, PostRow, STATE, Scanner,
    count,
};

/// Flag bytes of a scan entry.
const FLAG_BYTES: usize = 7;

/// The f32 at a byte offset of a scan entry.
fn word_f32(bytes: &[u8], at: usize) -> f32 {
    f32::from_ne_bytes([bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]])
}

/// The u32 at a byte offset of a scan entry.
pub fn word_u32(bytes: &[u8], at: usize) -> u32 {
    u32::from_ne_bytes([bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]])
}

/// A scan entry's flag bytes as bits 0..6.
pub fn flags(entry: &[u8]) -> u8 {
    let mut flags = 0u8;
    for i in 0..FLAG_BYTES {
        if entry[entry_field::proposed::FLAGS + i] != 0 {
            flags |= 1 << i;
        }
    }
    flags
}

/// The scanner's inputs out of its own scan entry.
pub fn scanner_of(entry: &[u8]) -> Scanner {
    let position = [
        word_f32(entry, entry_field::POSITION),
        word_f32(entry, entry_field::POSITION + 4),
        word_f32(entry, entry_field::POSITION + 8),
    ];
    let size = word_f32(entry, entry_field::SIZE);
    let range = word_f32(entry, entry_field::RANGE);
    let factor = word_f32(entry, entry_field::FACTOR);
    let mut runtime = [0u8; 8];
    runtime.copy_from_slice(&entry[entry_field::proposed::RUNTIME_ID..entry_field::proposed::RUNTIME_ID + 8]);
    Scanner { pos: position, range, factor, size, runtime: u64::from_ne_bytes(runtime) }
}

/// The contact's scan entry against the scanner's: position, distance, the pair bound, inputs, group.
fn geometry(entry: &[u8], a: &Scanner, group: u32, wide: u32, item: &mut Item) {
    let p = [
        word_f32(entry, entry_field::POSITION),
        word_f32(entry, entry_field::POSITION + 4),
        word_f32(entry, entry_field::POSITION + 8),
    ];
    let size = word_f32(entry, entry_field::SIZE);
    let visibility = word_f32(entry, entry_field::proposed::VISIBILITY);
    let dx = p[0] - a.pos[0];
    let dy = p[1] - a.pos[1];
    let dz = p[2] - a.pos[2];
    for (slot, value) in item.pos.iter_mut().zip(p) {
        *slot = value.to_bits();
    }
    item.distance = math::sqrtf(dx * dx + dy * dy + dz * dz).to_bits();
    item.bound = (a.range * a.factor * (visibility + 1.0f32) + a.size + size).to_bits();
    item.visibility = visibility.to_bits();
    item.size = size.to_bits();
    item.flags = flags(entry);
    item.group = group;
    item.wide = wide as u8;
    item.state |= FOUND;
}

/// Keeps the LIST smallest runtime IDs of the edge candidates, sorted.
fn edge_add(r: &mut PostRow, item: &Item) {
    let n = r.edges.min(LIST as u32) as usize;
    let mut at = n;
    while at != 0 && r.edge[at - 1].runtime > item.runtime {
        at -= 1;
    }
    if at == LIST {
        return;
    }
    let moved = n.min(LIST - 1) - at;
    for k in (0..moved).rev() {
        r.edge[at + 1 + k] = r.edge[at + k];
    }
    r.edge[at] = *item;
    if r.edges < LIST as u32 {
        r.edges += 1;
    }
}

/// The two ID lists a walk checks a scan entry against.
pub struct Walk<'a> {
    /// Contacts in the new set.
    pub now: usize,
    /// Contacts in the old set.
    pub old: usize,
    /// The unit's contacts now, sorted.
    pub new_set: &'a [u64],
    /// The scan entry's contacts before, sorted.
    pub old_set: &'a [u64],
}

/// One entry of the walk: fills an item of the row's lists, or becomes an edge candidate.
fn consider(r: &mut PostRow, entry: &[u8], a: &Scanner, group: u32, wide: u32, set: &Walk<'_>) {
    let id = entry_id(entry);
    if id == a.runtime {
        return;
    }
    let mut hit = false;
    for (items, listed) in [(&mut r.plus, r.added), (&mut r.minus, r.removed)] {
        for item in items.iter_mut().take((listed as usize).min(LIST)) {
            if item.runtime == id && item.state & FOUND == 0 {
                geometry(entry, a, group, wide, item);
                hit = true;
                break;
            }
        }
        if hit {
            break;
        }
    }
    if hit || !has(set.new_set, set.now, id) || !has(set.old_set, set.old, id) {
        return;
    }
    let mut item = NO_ITEM;
    item.runtime = id;
    geometry(entry, a, group, wide, &mut item);
    if f32::from_bits(item.distance) >= EDGE * f32::from_bits(item.bound) {
        edge_add(r, &item);
    }
}

/// The runtime ID a scan entry belongs to.
fn entry_id(entry: &[u8]) -> u64 {
    let mut id = [0u8; 8];
    id.copy_from_slice(&entry[entry_field::proposed::RUNTIME_ID..entry_field::proposed::RUNTIME_ID + 8]);
    u64::from_ne_bytes(id)
}

/// One walk over the sector's scan entries: the listed contacts' inputs and the edge candidates.
pub fn walk(r: &mut PostRow, groups: [usize; 2], a: &Scanner, set: &Walk<'_>, chunk: &mut [u8]) {
    let mut walked = 0usize;
    let mut at = groups[0];
    while at < groups[1] {
        for wide in 0..2u32 {
            let mut list = [0usize; 2];
            let vector = Address::new(at + if wide != 0 { group_field::WIDE } else { group_field::NEAR });
            if c_api::gwide_vector(vector, ENTRY_BYTES, ENTRIES_MAX, &mut list) == 0 {
                count(&STATE.failures);
                continue;
            }
            let group = ((at - groups[0]) / GROUP_BYTES) as u32;
            let mut e = list[0];
            while e < list[1] {
                let n = ((list[1] - e) / ENTRY_BYTES).min(CHUNK);
                if walked + n > ENTRIES_MAX {
                    count(&STATE.oversize);
                    return;
                }
                if !Address::new(e).read_into(&mut chunk[..n * ENTRY_BYTES]) {
                    count(&STATE.failures);
                    break;
                }
                for k in 0..n {
                    consider(r, &chunk[k * ENTRY_BYTES..(k + 1) * ENTRY_BYTES], a, group, wide, set);
                }
                e += n * ENTRY_BYTES;
                walked += n;
            }
        }
        at += GROUP_BYTES;
    }
}
