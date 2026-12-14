//! A captured record goes out as parts through the replay's queue, all of them or none.
use x4::CText;
use x4::Ordering::SeqCst;

use super::c_api::{self, OP_PART, REPLAY_EVENT_MAX, REPLAY_QUEUE};
use super::state::STATE;
use super::types::{PART_DATA, PART_HEAD, PARTS_MAX};

/// The record's first `n` bytes as parts: Ok, or why (nothing ran anywhere) (uifac_send).
pub fn send(n: u32) -> Result<(), CText> {
    let parts = n.wrapping_add(PART_DATA - 1) / PART_DATA;
    let mut pushed = 0u32;
    if n == 0 || parts > PARTS_MAX {
        return Err(CText::of(c"too_long"));
    }
    if REPLAY_QUEUE.wrapping_sub(c_api::queue_count()) < parts {
        return Err(CText::of(c"queue_full"));
    }
    for p in 0..parts {
        let mut part = [0u8; REPLAY_EVENT_MAX as usize];
        let at = p * PART_DATA;
        let k = if n - at < PART_DATA { n - at } else { PART_DATA };
        part[0] = STATE.seq.get();
        part[1] = p as u8;
        part[2] = parts as u8;
        let head = PART_HEAD as usize;
        STATE.record.with_mut(|record| {
            part[head..head + k as usize].copy_from_slice(&record[at as usize..(at + k) as usize]);
        });
        if c_api::push(OP_PART, &part[..(PART_HEAD + k) as usize]) == 0 {
            break;
        }
        pushed += 1;
    }
    STATE.seq.set(STATE.seq.get().wrapping_add(1));
    if pushed != parts {
        STATE.dropped.fetch_add(1, SeqCst);
        return Err(CText::of(if pushed != 0 { c"torn" } else { c"refused" }));
    }
    STATE.records_out.fetch_add(1, SeqCst);
    STATE.parts_out.fetch_add(i64::from(parts), SeqCst);
    Ok(())
}
