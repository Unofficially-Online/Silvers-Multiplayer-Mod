//! The ACTOR_RNG_ALL status row and the scope rows.
use x4::float::to_u64_c;
use x4::{Ordering, Row, os};

use super::state::STATE;
use super::types::{NAMES, ROW_RING, UNKNOWN_DRAWS, field, path::PATHS};

/// The sampled cost of one keyed call in nanoseconds, from the time stamp counter's rate since arming.
pub fn cost_ns(ticks: u64, calls: u64) -> u64 {
    let now = os::performance_counter();
    let frequency = os::performance_frequency();
    let tsc = os::timestamp_counter();
    let qpc0 = STATE.qpc0.get();
    let tsc0 = STATE.tsc0.get();
    if calls == 0 || tsc0 == 0 || tsc <= tsc0 || now <= qpc0 || frequency <= 0 {
        return 0;
    }
    let ns = ticks as f64 / calls as f64 * ((now.wrapping_sub(qpc0)) as f64 * 1e9 / frequency as f64)
        / (tsc.wrapping_sub(tsc0)) as f64;
    if ns >= 1.8e19 { u64::MAX } else { to_u64_c(ns) }
}

/// One scope row by absolute index (C's actor_all_row): 0 when there is none; an evicted row says evicted=1.
pub fn row_write(index: u64, row: &mut Row<'_>) -> i32 {
    let count = STATE.rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    if count > ROW_RING as i64 && index < (count - ROW_RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = &STATE.ring[(index % ROW_RING as u64) as usize];
    let mut draws = [0u8; 16];
    let draws_length = {
        let mut text = Row::begin(&mut draws);
        if r.draws.get() == UNKNOWN_DRAWS {
            text.append_text("unknown");
        } else {
            text.append_uint(r.draws.get());
        }
        text.len()
    };
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    let p = r.path.get() as usize;
    row.text("path", NAMES[if p < PATHS { p } else { 0 }]);
    row.hex64("id", r.id.get());
    row.chars("draws", &draws[..draws_length]);
    row.end()
}

/// Per path: the totals, the sampled cost per keyed call, then the last folded frame and its two sums.
pub fn status_write(row: &mut Row<'_>) {
    row.int("armed", STATE.armed.load(Ordering::SeqCst));
    row.u64("frames", STATE.frames.get());
    row.u64("last_tick", STATE.frame_tick.get());
    row.u64("table_full", STATE.table_full.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    let mut p = 0;
    while row.fits() && p < PATHS {
        let t = STATE.total.get()[p];
        let d = STATE.frame_delta.get()[p];
        let name = NAMES[p];
        row.key_join(name, "_keyed").append_u64(t[field::KEYED]);
        row.key_join(name, "_nested").append_u64(t[field::NESTED]);
        row.key_join(name, "_unmapped").append_u64(t[field::UNMAPPED]);
        row.key_join(name, "_created").append_u64(t[field::CREATED]);
        row.key_join(name, "_drawn").append_u64(t[field::DRAWN]);
        row.key_join(name, "_draws").append_u64(t[field::DRAWS]);
        row.key_join(name, "_unknown").append_u64(t[field::UNKNOWN]);
        row.key_join(name, "_ns").append_u64(cost_ns(t[field::TICKS], t[field::TIMED]));
        row.key_join(name, "_last").append_u64(d[field::KEYED]);
        row.append_text("/").append_u64(d[field::UNMAPPED]);
        row.append_text("/").append_u64(d[field::DRAWN]);
        row.append_text("/").append_u64(d[field::DRAWS]);
        row.key_join(name, "_keyset").append_hex64(d[field::KEYSET]);
        row.key_join(name, "_drawset").append_hex64(d[field::DRAWSET]);
        p += 1;
    }
}
