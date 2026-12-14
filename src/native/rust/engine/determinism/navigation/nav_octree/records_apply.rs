//! The octree lock protects the probe chains, request counters and hot join marks.
use x4::c::Word;

use super::c_api as c;
use super::types::{
    AGREED, DEADLINE, FREE, NEVER, NOCT_FRESH, NOCT_JOIN_MARKS, NOCT_RECORDS, REQUESTED, Record,
};

/// Power-of-two table mask for linear probing.
const MASK: usize = NOCT_RECORDS - 1;

/// Home of a request, using the high bits of the wrapping product.
pub fn slot(key: u64) -> usize {
    (key.wrapping_mul(11_400_714_819_323_198_485) >> 48) as usize & MASK
}

/// Stop at the first free slot, or after a complete circuit.
pub fn find(key: u64) -> Option<Word<Record>> {
    let home = slot(key);
    for distance in 0..NOCT_RECORDS {
        let place = c::entry(&c::records, (home + distance) & MASK);
        let record = place.get();
        if record.state == FREE {
            return None;
        }
        if record.key == key {
            return Some(place);
        }
    }
    None
}

/// Reserve a cleared record for the caller to open, keeping at least a quarter of the table free.
pub fn insert(key: u64) -> Option<Word<Record>> {
    let count = c::record_count.get();
    if count as usize >= NOCT_RECORDS * 3 / 4 {
        c::fail(c"records_full");
        return None;
    }
    let mut index = slot(key);
    while c::entry(&c::records, index).get().state != FREE {
        index = (index + 1) & MASK;
    }
    let place = c::entry(&c::records, index);
    place.set(Record { key, ..Record::default() });
    c::record_count.set(count + 1);
    let size = u64::from(count + 1);
    if size > c::max_records.get() {
        c::max_records.set(size);
    }
    Some(place)
}

/// Shift a record back only when the hole is on its probe path from home.
pub fn erase(mut hole: usize) {
    let first = c::entry(&c::records, hole);
    if first.get().live() {
        c::live.set(c::live.get().wrapping_sub(1));
    }
    first.set(Record::default());
    c::record_count.set(c::record_count.get().wrapping_sub(1));
    let mut scan = hole;
    loop {
        scan = (scan + 1) & MASK;
        let place = c::entry(&c::records, scan);
        let record = place.get();
        if record.state == FREE {
            return;
        }
        let home = slot(record.key);
        if (hole.wrapping_sub(home) & MASK) < (scan.wrapping_sub(home) & MASK) {
            c::entry(&c::records, hole).set(record);
            place.set(Record::default());
            hole = scan;
        }
    }
}

/// Both deadline modes keep unpublished octrees out of lookups.
pub fn deadline() -> bool {
    c::mode() >= DEADLINE && c::installed() != 0 && c::lock_ready() != 0
}

/// Queue a newly opened key for assignment at the next join. Overflow leaves the request live.
fn queue(key: u64) {
    let index = c::fresh_count.get();
    if index as usize >= NOCT_FRESH {
        c::fail(c"fresh_full");
        return;
    }
    c::fresh_count.set(index + 1);
    c::entry(&c::fresh, index as usize).set(key);
}

/// Open at most one request per key. The deadline reads the frame again after recording the opening.
pub fn request(id: u64, flag: u32) {
    let key = id.wrapping_mul(2).wrapping_add(u64::from(flag & 1));
    if id == 0 || find(key).is_some() {
        return;
    }
    let Some(place) = insert(key) else {
        return;
    };
    let mut record = place.get();
    record.state = REQUESTED;
    let generation = c::generation.get().wrapping_add(1);
    c::generation.set(generation);
    record.generation = generation;
    record.opened = c::frame();
    place.set(record);
    c::requested.set(c::requested.get().wrapping_add(1));
    c::live.set(c::live.get().wrapping_add(1));
    if c::mode() == AGREED {
        record.due = NEVER;
        place.set(record);
        queue(key);
    } else {
        record.due = c::frame().wrapping_add(u64::from(c::delay()));
        place.set(record);
        if record.due < c::next_due.get() {
            c::next_due.set(record.due);
        }
    }
}

/// A missing result that a later build must hide on the joining client.
pub fn marked(key: u64) -> bool {
    (0..c::mark_count.get() as usize).any(|i| c::entry(&c::marks, i).get() == key)
}

/// Ignore duplicate marks and silently stop at the hot join limit.
pub fn mark(key: u64) {
    if marked(key) {
        return;
    }
    let index = c::mark_count.get();
    if (index as usize) < NOCT_JOIN_MARKS {
        c::mark_count.set(index + 1);
        c::entry(&c::marks, index as usize).set(key);
    }
}
