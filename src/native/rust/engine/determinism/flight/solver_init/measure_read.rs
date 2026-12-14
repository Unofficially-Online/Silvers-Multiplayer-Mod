//! 'measure': the blocks queued at their fill read back once a tick old, the bytes still holding the pattern
//! counted with their first 8 runs (C's sinit_measure_tick; a block freed since reads as whatever is there: a
//! diagnostic). Main thread.
use x4::Ordering::SeqCst;
use x4::gate;
use x4::mem::read_bytes;

use super::state::STATE;
use super::types::{MEASURE_ROWS, MeasureRow, Pending};

/// Bytes read in one guarded read.
const CHUNK: usize = 4096;

/// The row of one queued block: its pattern bytes and their runs (unset 0xffffffff: unreadable).
fn row_of(p: &Pending, pattern: u8) -> MeasureRow {
    let mut r = MeasureRow::ZERO;
    r.tick = p.tick;
    r.site = p.site;
    r.size = p.size;
    let mut buf = [0u8; CHUNK];
    let mut last_end = u32::MAX;
    let mut at = 0u32;
    while at < p.size {
        let len = if p.size - at < CHUNK as u32 { p.size - at } else { CHUNK as u32 };
        if !read_bytes(p.block.offset(at as usize).as_c(), &mut buf[..len as usize]) {
            r.unset = u32::MAX;
            break;
        }
        for (k, &byte) in buf[..len as usize].iter().enumerate() {
            if byte != pattern {
                continue;
            }
            r.unset += 1;
            let off = at + k as u32;
            if off == last_end {
                // the current run goes on
                if r.ranges <= 8 {
                    r.range_len[r.ranges as usize - 1] += 1;
                }
            } else {
                if r.ranges < 8 {
                    r.range_at[r.ranges as usize] = off;
                    r.range_len[r.ranges as usize] = 1;
                }
                r.ranges += 1;
            }
            last_end = off + 1;
        }
        at += CHUNK as u32;
    }
    r
}

/// The queued blocks of earlier ticks read back into rows, in queue order, until one is not yet a tick old
/// (or not yet written) or the rows are full.
pub fn measure_tick() {
    let m = &STATE.measure;
    let n = i64::from(m.pending_n.load(SeqCst)).min(MEASURE_ROWS as i64);
    let pattern = STATE.arming.pattern.get();
    while i64::from(m.measured.get()) < n && (m.rows_n.get() as usize) < MEASURE_ROWS {
        let p = m.pending.at(m.measured.get() as usize);
        if p.block.is_null() || p.tick >= gate::tick() {
            break;
        }
        let index = m.rows_n.get() as usize;
        m.rows_n.set(m.rows_n.get() + 1);
        m.rows.set_at(index, row_of(&p, pattern));
        m.measured.set(m.measured.get() + 1);
    }
}
