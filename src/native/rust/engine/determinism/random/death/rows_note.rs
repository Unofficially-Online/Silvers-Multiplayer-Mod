//! The two diagnostic row rings' writers (C's death_all_note and wreck_clock_note): a keyed death in an
//! admitted step (the UI thread), and each wreck pose read in the wreck clock's ticks (any thread).
use x4::c::Opaque;
use x4::{Ordering, gate};

use super::state::STATE;
use super::types::{ALL_ROWS, WRECK_ROWS};

/// One keyed death: tick, key, reason, the listener's time and the thread's game time as it entered.
pub fn all_note(tick: u64, key: u64, reason: u32, time: f64, clock: u64) {
    let count = STATE.all_row_count.get();
    let row = &STATE.all_ring[(count % ALL_ROWS) as usize];
    row.tick.set(tick);
    row.key.set(key);
    row.reason.set(reason);
    row.time.set(time.to_bits());
    row.clock.set(clock);
    STATE.all_row_count.set(count.wrapping_add(1));
}

/// One wreck pose read of controller `this` when the tick is in the wreck clock's window: the time asked for,
/// the thread's game times, the thread (0 UI, 1 main, 2 other) and the first four X4 return addresses.
pub fn wreck_note(this: Opaque, time: f64, cur: u64, prev: u64, thread: u32, chain: &[u32; 4]) {
    let last = STATE.wreck_last.get();
    if last == 0 || !(STATE.wreck_first.get()..=last).contains(&gate::tick()) {
        return;
    }
    let index = STATE.wreck_count.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.wreck_ring[(index as u64 % WRECK_ROWS) as usize];
    row.tick.set(gate::tick());
    row.this.set(this.value() as u64);
    row.time.set(time.to_bits());
    row.cur.set(cur);
    row.prev.set(prev);
    row.thread.set(thread as u8);
    for (cell, &rva) in row.chain.iter().zip(chain) {
        cell.set(rva);
    }
}
