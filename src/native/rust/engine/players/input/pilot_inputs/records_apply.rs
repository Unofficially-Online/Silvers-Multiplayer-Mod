//! Choose each slot's input for the current tick before the release to pathing.
use x4::CText;

use super::c_api as c;
use super::presence_resolve::{dropped, silent};
use super::record_decode::record;
use super::script_compute::script;
use super::types::{RING, Record, SCRIPT};

/// Distinguish a missing slot from a bad packet or a packet captured at the wrong tick.
fn from_wire(index: usize, tick: u64) -> Option<Record> {
    let entry = (tick % RING) as usize;
    if c::staged_tick(entry) != tick || c::staged_mask(entry) & (1 << index) == 0 {
        c::count_missing();
        c::set_stage(CText::of(c"missing_record"));
        return None;
    }
    let decoded = record(&c::staged_packet(entry, index));
    let expected = || tick.wrapping_sub(u64::from(c::delay.get())) as u16;
    if let Some(r) = decoded
        && r.capture16 == expected()
    {
        return Some(r);
    }
    c::set_stage(CText::of(c"delay_mismatch"));
    None
}

/// An absent slot may have become silent because the relay dropped its client.
fn count_skip(slot: u32, tick: u64) {
    if tick >= u64::from(c::delay.get()) && dropped(slot, tick.wrapping_sub(u64::from(c::delay.get()))) {
        c::count_dropped();
    } else {
        c::count_absent();
    }
}

/// Clear driving first, even outside the window. Stop immediately on the first failed wire check.
pub fn frame(tick: u64) -> bool {
    let active = tick >= c::start.get() && tick <= c::stop.get();
    let mut i = 0;
    while i < c::slot_count.get() as usize {
        let index = i;
        i += 1;
        let slot = i as u32;
        c::set_driving(index, 0);
        if !active || c::stock.get() & (1 << index) != 0 {
            continue;
        }
        if silent(slot, tick, c::delay.get()) {
            count_skip(slot, tick);
            continue;
        }
        let record = if c::source.get() == SCRIPT {
            script(slot, tick, c::start.get())
        } else if let Some(record) = from_wire(index, tick) {
            record
        } else {
            return false;
        };
        c::save_record(index, &record);
        if c::resolved(index) == 0 {
            c::count_unresolved();
        } else if c::has_solver(index) == 0 {
            c::count_no_solver();
        } else {
            c::set_driving(index, 1);
        }
    }
    true
}
