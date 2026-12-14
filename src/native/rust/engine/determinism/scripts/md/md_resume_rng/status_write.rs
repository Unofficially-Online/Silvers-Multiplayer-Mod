//! The MD_RESUME_RNG status row and one census row per keyed draw.
use x4::{CText, Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::{NAME_BYTES, RING, UNKNOWN_STEPS};

/// The MD_RESUME_RNG status row (C's md_resume_status).
pub fn status_write(row: &mut Row<'_>) {
    let cursor = cursor_read();
    let dropped = if cursor > RING as i64 { cursor - RING as i64 } else { 0 };
    row.int("armed", STATE.armed.get());
    row.int("installed", STATE.installed.get());
    row.int("active", STATE.active.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.get());
    row.i64("calls", STATE.calls.load(Ordering::SeqCst));
    row.i64("keyed", STATE.keyed.load(Ordering::SeqCst));
    row.i64("passed", STATE.passed.load(Ordering::SeqCst));
    row.i64("unnamed", STATE.unnamed.load(Ordering::SeqCst));
    row.i64("threads", STATE.threads.load(Ordering::SeqCst));
    row.i64("foreign", STATE.foreign.load(Ordering::SeqCst));
    row.i64("table_full", STATE.table_full.load(Ordering::SeqCst));
    row.u64("draws", STATE.draws.get());
    row.i64("draws_unknown", STATE.draws_unknown.load(Ordering::SeqCst));
    row.hex64("keyset", STATE.keyset.get());
    row.hex64("drawset", STATE.drawset.get());
    row.hex64("delayset", STATE.delayset.get());
    row.i64("records", cursor);
    row.i64("dropped", dropped);
    row.uint("ring", RING as u32);
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    row.i64("cue_refused", c_api::cue_refusals());
    row.ctext("cue_refusal", CText::from_c(c_api::cue_refusal()));
}

/// The ring's cursor: rows written so far (C's InterlockedCompareExchange64(&md_resume_cursor, 0, 0)).
pub fn cursor_read() -> i64 {
    STATE.cursor.load(Ordering::SeqCst)
}

/// The census row of keyed draw `index` below `cursor`, evicted=1 past the ring (C's md_resume_row).
pub fn row_write(index: u64, cursor: i64, row: &mut Row<'_>) {
    if cursor > RING as i64 && index < (cursor - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return;
    }
    let r = &STATE.ring[(index % RING as u64) as usize];
    let mut name = r.name.get();
    name[NAME_BYTES - 1] = 0;
    let length = name.iter().position(|&b| b == 0).unwrap_or(NAME_BYTES);
    for byte in &mut name[..length] {
        if *byte <= 32 || *byte > 126 || *byte == b'|' {
            *byte = b'_';
        }
    }
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.hex64("owner", r.owner.get());
    row.u64("slot", r.slot.get());
    row.hex64("activation", r.activation.get());
    row.u64("ord", r.ordinal.get());
    row.hex64("key", r.key.get());
    row.hex64("natural", r.natural.get());
    row.hex64("exit", r.exit.get());
    row.i64("draws", steps_signed(r.draws.get()));
    row.hex64("delay", r.delay.get());
    row.uint("unnamed", u32::from(r.unnamed.get()));
    row.uint("thread", u32::from(r.thread.get()));
    if length == 0 {
        row.text("name", "-");
    } else {
        row.chars("name", &name[..length]);
    }
}

/// A step count as the row prints it: -1 when not known.
fn steps_signed(steps: u32) -> i64 {
    if steps == UNKNOWN_STEPS { -1 } else { i64::from(steps) }
}
