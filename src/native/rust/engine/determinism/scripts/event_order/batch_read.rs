//! X4 owns the batch. Only the source, event and time move between slots.
use x4::Address;
use x4::data::due_event_slot;

use super::c_api;
use super::types::{Entry, STRIDE};

/// Copy a slot's three words in the same order as the native loop.
pub fn read(batch: Address, index: u64) -> Entry {
    let slot = batch.offset(index as usize * STRIDE);
    Entry {
        source: slot.offset(due_event_slot::SOURCE).load_plain(),
        event: slot.offset(due_event_slot::EVENT).load_plain(),
        time: slot.offset(due_event_slot::TIME).load_plain(),
    }
}

/// Leave every other slot field in place for the native release.
pub fn write(batch: Address, index: u64, entry: Entry) {
    let slot = batch.offset(index as usize * STRIDE);
    slot.offset(due_event_slot::SOURCE).store_plain(entry.source);
    slot.offset(due_event_slot::EVENT).store_plain(entry.event);
    slot.offset(due_event_slot::TIME).store_plain(entry.time);
}

/// Search from the last delivery's successor and then wrap, comparing all bits of the due time.
pub fn find(batch: Address, count: u64, target: Entry) -> Option<u64> {
    let matches = |&index: &u64| {
        let entry = read(batch, index);
        entry.source == target.source && entry.event == target.event && entry.time == target.time
    };
    (c_api::next.get()..count).find(matches).or_else(|| (0..c_api::next.get().min(count)).find(matches))
}
