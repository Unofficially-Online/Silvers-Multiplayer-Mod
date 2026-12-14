//! Deterministic test controls indexed by slot and capture tick.
use super::types::{ASSIST, Record};

/// Alternate direction between slots and repeat five 120-tick segments, with neutral before the start.
pub fn script(slot: u32, tick: u64, start: u64) -> Record {
    let mut record = Record { mode: ASSIST, capture16: tick as u16, ..Record::default() };
    let direction: i16 = if slot & 1 != 0 { 1 } else { -1 };
    let segment = tick.checked_sub(start).map(|elapsed| elapsed / 120 % 5);
    match segment {
        Some(0) => record.q[2] = 32767,
        Some(1) => {
            record.q[2] = 32767;
            record.q[4] = direction * 16384;
        }
        Some(2) => {
            record.q[2] = 16384;
            record.q[3] = direction * 16384;
        }
        Some(3) => {
            record.q[0] = direction * 32767;
            record.q[5] = direction * 16384;
        }
        _ => {}
    }
    record.q[6] = record.q[2];
    record
}
