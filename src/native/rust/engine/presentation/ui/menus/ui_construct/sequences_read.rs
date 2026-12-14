//! Sequences in X4's memory: a sequence's entries, an entry's index, the class test, a container's planned
//! sequence, a sequence's fingerprint, a known construction ID, the plot.
use x4::Address;
use x4::data::{construction_entry, construction_sequence};
use x4::facts::Slot;

use super::c_api;
use super::names_read::{connection_name, macro_name};
use super::pointers_read::pointer_at;
use super::types::{BASE_NONE, FNV_BASIS, NONE, Name, PLOT_WORDS};

/// A sequence's entry vector: its begin (NULL when it has none or it does not read) and its count (C's
/// uicons_entries; the count is 0 with a NULL begin).
pub fn entries(sequence: Address) -> (Address, usize) {
    let begin = pointer_at(sequence);
    let end = if sequence.is_null() { Address::NULL } else { pointer_at(sequence.offset(8)) };
    if begin.is_null() || end < begin {
        return (Address::NULL, 0);
    }
    (begin, (end.value() - begin.value()) / 8)
}

/// `entry`'s index in the vector, NONE when it is not there (C's uicons_index_of).
pub fn index_of(entries: Address, count: usize, entry: Address) -> u32 {
    if entry.is_null() {
        return NONE;
    }
    for index in 0..count.min(NONE as usize) {
        if pointer_at(entries.offset(index * 8)) == entry {
            return index as u32;
        }
    }
    NONE
}

/// The object's own class test through its vtable `slot`, as the stock code asks (C's uicons_is).
pub fn is(object: Address, slot: Slot, kind: u32) -> bool {
    !object.is_null() && c_api::call_class_test(object, slot, kind) != 0
}

/// A container's planned sequence, NULL none (C's uicons_planned).
pub fn planned(container: Address) -> Address {
    if container.is_null() {
        return Address::NULL;
    }
    c_api::call_planned(container)
}

/// The fingerprint of a sequence: every entry's ID, names, predecessor, transform, flags, then the bookmark and
/// the flag (C's uicons_fingerprint; a part that does not read is left out, a value read as 0).
pub fn fingerprint(sequence: Address) -> u64 {
    if sequence.is_null() {
        return BASE_NONE;
    }
    let (begin, count) = entries(sequence);
    let mut hash = c_api::fnv(&(count as u64).to_ne_bytes(), FNV_BASIS);
    let mut name: Name = [0; _];
    for index in 0..if begin.is_null() { 0 } else { count } {
        let entry = pointer_at(begin.offset(index * 8));
        if entry.is_null() {
            hash = c_api::fnv(b"-", hash);
            continue;
        }
        let id = entry.offset(construction_entry::proposed::ID).read::<u64>().unwrap_or(0);
        hash = c_api::fnv(&id.to_ne_bytes(), hash);
        if let Some(n) = macro_name(pointer_at(entry.offset(construction_entry::proposed::MACRO)), &mut name)
        {
            hash = c_api::fnv(&name[..=n], hash);
        }
        if let Some(n) =
            connection_name(pointer_at(entry.offset(construction_entry::proposed::CONNECTION)), &mut name)
        {
            hash = c_api::fnv(&name[..=n], hash);
        }
        let predecessor =
            index_of(begin, count, pointer_at(entry.offset(construction_entry::proposed::PREDECESSOR)));
        hash = c_api::fnv(&predecessor.to_ne_bytes(), hash);
        let predecessor_connection = entry.offset(construction_entry::proposed::PREDECESSOR_CONNECTION);
        if let Some(n) = connection_name(pointer_at(predecessor_connection), &mut name) {
            hash = c_api::fnv(&name[..=n], hash);
        }
        let mut transform = [0u8; 0x40];
        if entry.offset(construction_entry::proposed::TRANSFORM).read_into(&mut transform) {
            hash = c_api::fnv(&transform, hash);
        }
        let mut flags = [0u8; 3];
        if entry.offset(construction_entry::proposed::FIXED).read_into(&mut flags) {
            hash = c_api::fnv(&flags, hash);
        }
    }
    let bookmark =
        sequence.offset(construction_sequence::proposed::CURRENT_BOOKMARK).read::<u32>().unwrap_or(0);
    let flag = sequence.offset(construction_sequence::proposed::FLAG).read::<u8>().unwrap_or(0);
    hash = c_api::fnv(&bookmark.to_ne_bytes(), hash);
    c_api::fnv(&[flag], hash)
}

/// The planned sequence holds an entry with this construction ID (C's uicons_known_id).
pub fn known_id(planned: Address, id: u64) -> bool {
    let (begin, count) = entries(planned);
    if id == 0 || begin.is_null() {
        return false;
    }
    (0..count).any(|index| {
        let entry = pointer_at(begin.offset(index * 8));
        !entry.is_null() && entry.read::<u64>() == Some(id)
    })
}

/// The plot's size and centre words through the build family's functions, zeros without them (C's uicons_plot).
pub fn plot(container: u64) -> [u32; PLOT_WORDS] {
    let mut out = [0u32; PLOT_WORDS];
    if c_api::plot_ready() != 0 {
        c_api::plot_read(&mut out, container);
    }
    out
}
