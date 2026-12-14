//! Bind once to the unique active Run frame and recheck its identity at every cursor observation.
use x4::Address;

use super::c_api as c;
use super::state::{add, stage, table};
use super::types::WORDS;
use super::x4_needs::{self, CURSOR_OFFSET};

/// A single return address followed by this worker, with room for the cursor above the stack limit.
pub fn scan(
    count: usize,
    low: usize,
    limit: usize,
    ret: u64,
    worker: u64,
    word: impl Fn(usize) -> u64,
) -> Option<usize> {
    let mut matches = 0u32;
    let mut entry = 0;
    for i in 0..count.saturating_sub(1) {
        if word(i) == ret && word(i + 1) == worker {
            entry = low.wrapping_add(i.wrapping_mul(8));
            matches = matches.wrapping_add(1);
        }
    }
    if matches != 1 || entry < limit.wrapping_add(CURSOR_OFFSET) || entry.wrapping_sub(CURSOR_OFFSET) < limit
    {
        return None;
    }
    Some(entry)
}

/// Read both words together so that the worker is checked against the same frame.
pub fn frame_ok() -> bool {
    let entry = Address::new(c::schedule_entry.get());
    !entry.is_null()
        && entry.read::<[u64; 2]>().is_some_and(|[ret, owner]| {
            ret == x4_needs::return_address() && owner == c::worker().value() as u64
        })
}

/// Snapshot only the searched part of the stack into the native static window.
fn find_frame(base: usize, limit: usize, owner: Address) -> Option<usize> {
    let low = limit.max(base.saturating_sub(WORDS * 8));
    table(&c::window).with_mut(|window| {
        let words = &mut window[..(base - low) / 8];
        if !Address::new(low).read_slice(words) {
            return None;
        }
        scan(words.len(), low, limit, x4_needs::return_address(), owner.value() as u64, |i| words[i])
    })
}

/// A worker already bound cannot be replaced or move its frame.
pub fn bind() -> bool {
    let Some(worker) = x4_needs::worker() else {
        return stage(c"worker", false);
    };
    if !c::worker().is_null() {
        return (worker == c::worker() && frame_ok()) || stage(c"frame_moved", false);
    }
    let Some((base, limit)) = x4_needs::stack_bounds(c::find_teb()) else {
        return stage(c"thread", false);
    };
    let Some(entry) = find_frame(base, limit, worker) else {
        return stage(c"frame", false);
    };
    c::set_worker(worker);
    c::schedule_entry.set(entry);
    c::set_slot(Address::new(entry.wrapping_sub(CURSOR_OFFSET)));
    add(&c::binds, 1);
    frame_ok() || stage(c"frame", false)
}
