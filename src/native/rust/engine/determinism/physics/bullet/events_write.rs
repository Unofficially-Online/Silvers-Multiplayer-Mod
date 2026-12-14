//! Diagnostic rows are optional. Suppressing or dropping one never changes a draw.
use x4::data::bullet;
use x4::{Address, Cell, gate, mem};

use super::c_api::{self, Record, Track};
use super::types::EVENTS;

/// Append the identity and ordinal, publishing the count before clearing the record as in C.
pub fn append(track: Track, created: u32) -> Option<Record> {
    if c_api::play_mode() != 0 {
        return None;
    }
    if c_api::EVENT_COUNT.get() == EVENTS as u32 {
        c_api::count_drop();
        return None;
    }
    let index = c_api::EVENT_COUNT.get();
    c_api::EVENT_COUNT.set(index.wrapping_add(1));
    let record = c_api::record(index);
    record.clear();
    let event = record.fields();
    event.tick.set(gate::tick());
    event.actor.set(track.fields().actor.get());
    event.slot.set(track.fields().slot.get());
    event.spawn.set(track.fields().spawn.get());
    event.call.set(track.fields().calls.get());
    event.created.set(created);
    Some(record)
}

/// Retain even a partial guarded copy when an eight- or four-byte read fails.
fn read<T: mem::Plain>(at: Address, field: &Cell<T>) -> bool {
    let mut value = field.get();
    let ok = mem::read_into(at.as_c(), &mut value);
    field.set(value);
    ok
}

/// Read hit-test timing before hit count and count at most one failure per sample.
pub fn sample(object: Address, check: &Cell<u64>, hits: &Cell<i32>) {
    if !read(object.offset(bullet::LAST_TEST_TIME), check) || !read(object.offset(bullet::HITS), hits) {
        c_api::count_failure();
    }
}
