//! The AI_WAIT_RNG status row and one census row per keyed restore.
use x4::{Ordering, Row};

use super::c_api;
use super::names_find::name_find;
use super::state::STATE;
use super::types::{NAME_BYTES, RING, UNKNOWN_STEPS};

/// The AI_WAIT_RNG status row (C's ai_wait_status).
pub fn status_write(row: &mut Row<'_>) {
    let cursor = STATE.cursor.load(Ordering::SeqCst);
    let dropped = if cursor > RING as i64 { cursor - RING as i64 } else { 0 };
    let armed = STATE.armed.get();
    row.int("armed", armed);
    row.int("installed", i32::from(armed != 0 && c_api::world_wait_installed()));
    row.int("shared", STATE.shared.get());
    row.int("active", STATE.active.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.get());
    row.i64("calls", STATE.calls.load(Ordering::SeqCst));
    row.i64("keyed", STATE.keyed.load(Ordering::SeqCst));
    row.i64("passed", STATE.passed.load(Ordering::SeqCst));
    row.i64("foreign", STATE.foreign.load(Ordering::SeqCst));
    row.i64("unmapped", STATE.unmapped.load(Ordering::SeqCst));
    row.i64("threads", STATE.threads.load(Ordering::SeqCst));
    row.i64("table_full", STATE.table_full.load(Ordering::SeqCst));
    row.i64("nodraw", STATE.nodraw.load(Ordering::SeqCst));
    row.u64("draws", STATE.draws.get());
    row.i64("draws_unknown", STATE.draws_unknown.load(Ordering::SeqCst));
    row.hex64("keyset", STATE.keyset.get());
    row.hex64("drawset", STATE.drawset.get());
    row.hex64("dueset", STATE.dueset.get());
    row.i64("gaps", STATE.gaps.load(Ordering::SeqCst));
    row.u64("gap_draws", STATE.gap_draws.get());
    row.i64("gap_unknown", STATE.gap_unknown.load(Ordering::SeqCst));
    row.i64("records", cursor);
    row.i64("dropped", dropped);
    row.uint("ring", RING as u32);
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}

/// The ring's cursor: rows written so far (C's InterlockedCompareExchange64(&ai_wait_cursor, 0, 0)).
pub fn cursor_read() -> i64 {
    STATE.cursor.load(Ordering::SeqCst)
}

/// The census row of keyed restore `index` below `cursor` (C's ai_wait_row after its check of the index); an
/// evicted row says evicted=1 so the probe keeps going.
pub fn row_write(index: u64, cursor: i64, row: &mut Row<'_>) {
    if cursor > RING as i64 && index < (cursor - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return;
    }
    let r = &STATE.ring[(index % RING as u64) as usize];
    let mut name = [0u8; NAME_BYTES];
    let mut length = 0;
    if let Some(slot) = name_find(r.script.get()) {
        let known = STATE.names[slot].name.get();
        length = known.iter().position(|&b| b == 0).unwrap_or(NAME_BYTES).min(NAME_BYTES - 1);
        name[..length].copy_from_slice(&known[..length]);
    }
    for byte in &mut name[..length] {
        if *byte <= 32 || *byte > 126 || *byte == b'|' {
            *byte = b'_';
        }
    }
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.hex64("owner", r.owner.get());
    row.hex64("script", r.script.get());
    row.uint("version", r.version.get());
    row.u64("slot", r.slot.get());
    row.u64("pc", r.pc.get());
    row.hex64("start", r.start.get());
    row.u64("ord", r.ordinal.get());
    row.hex64("key", r.key.get());
    row.hex64("natural", r.natural.get());
    row.hex64("exit", r.exit.get());
    row.i64("draws", steps_signed(r.draws.get()));
    row.hex64("due", r.due.get());
    row.i64("pre", steps_signed(r.pre.get()));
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
