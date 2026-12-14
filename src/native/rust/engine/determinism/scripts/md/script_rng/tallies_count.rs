//! Per-tick ordinals, tallies and census rows (C's md/script_rng/tallies.h).
use core::sync::atomic::Ordering;

use x4::gate;
use x4::lockstep::mix;

use super::keys_compute::steps;
use super::state::STATE;
use super::types::*;

/// The per-tick ordinal of (owner, stream, detail): 1 for the first scope this tick; 0 when the bounded table is
/// exhausted. A slot of an older epoch is empty, so a new tick clears the table with one increment.
pub fn count_ordinal(owner: u64, stream: u64, detail: u64) -> u64 {
    let stream = mix(stream ^ mix(detail));
    let first = (mix(owner ^ mix(stream)) & (ORDINAL_SLOTS as u64 - 1)) as usize;
    let epoch = STATE.epoch.get();
    for n in 0..PROBES {
        let slot = &STATE.slots[(first + n) & (ORDINAL_SLOTS - 1)];
        if slot.epoch.get() != epoch {
            slot.epoch.set(epoch);
            slot.owner.set(owner);
            slot.stream.set(stream);
            slot.count.set(1);
            return 1;
        }
        if slot.owner.get() == owner && slot.stream.get() == stream {
            slot.count.set(slot.count.get().wrapping_add(1));
            return u64::from(slot.count.get());
        }
    }
    0
}

/// Open the tally of `tick` (and of the boot phase) unless it is open: the old one becomes the last, the ordinal
/// table a new epoch (a wrapped epoch clears it).
pub fn count_tick(tick: u64) {
    let phase = gate::boot_phase() as u32;
    let now = STATE.now.get();
    if now.open != 0 && now.tick == tick && now.phase == phase {
        return;
    }
    if now.open != 0 {
        STATE.last.set(now);
    }
    STATE.now.set(Tally::ZERO);
    let mut now = Tally::ZERO;
    now.tick = tick;
    now.phase = gate::boot_phase() as u32;
    now.open = 1;
    STATE.now.set(now);
    STATE.epoch.set(STATE.epoch.get().wrapping_add(1));
    if STATE.epoch.get() == 0 {
        for slot in &STATE.slots {
            slot.owner.set(0);
            slot.stream.set(0);
            slot.count.set(0);
            slot.epoch.set(0);
        }
        STATE.epoch.set(1);
    }
}

/// Write one census row of frame `f` at the next cursor.
pub fn count_row(f: &Frame, exit: u64, draws: u32) {
    let index = STATE.cursor.fetch_add(1, Ordering::SeqCst);
    let row = &STATE.ring[(index as u64 % RING_ROWS as u64) as usize];
    row.tick.set(f.tick.get());
    row.owner.set(f.id.owner.get());
    row.stream.set(f.id.stream.get());
    row.detail.set(f.id.detail.get());
    row.ordinal.set(f.ordinal.get());
    row.key.set(f.key.get());
    row.parent.set(f.parent_key.get());
    row.seed.set(f.seed.get());
    row.exit.set(exit);
    row.caller.set(f.saved.get());
    row.draws.set(draws);
    row.depth.set(f.depth.get());
    row.source.set(f.source.get() as u8);
    row.state.set(f.state.get() as u8);
    row.kind.set(f.id.kind.get() as u8);
    row.instance.set(f.id.instance.get() as u8);
    row.seeded.set(f.seeded.get() as u8);
    row.why.set(f.why.get() as u8);
    row.name.set(f.id.name.get());
    row.pc_begin.set(f.pc_begin.get());
    row.pc_end.set(f.pc_end.get());
    row.range_begin.set(f.range_begin.get());
    row.range_end.set(f.range_end.get());
}

/// Tally a keyed scope that owned its stream: its kind, its draws and its key; a row when rows are on.
pub fn count_keyed(f: &Frame, exit: u64) {
    let draws = steps(f.seed.get(), exit);
    let mut now = STATE.now.get();
    if f.state.get() == STATE_OUTER {
        now.outer = now.outer.wrapping_add(1);
    } else {
        now.child = now.child.wrapping_add(1);
    }
    if draws == u32::MAX {
        now.unknown = now.unknown.wrapping_add(1);
        STATE.draws_unknown.bump();
    } else {
        now.draws = now.draws.wrapping_add(u64::from(draws));
        STATE.draws.set(STATE.draws.get().wrapping_add(u64::from(draws)));
    }
    now.keyset = now.keyset.wrapping_add(mix(f.key.get()));
    now.drawset =
        now.drawset.wrapping_add(mix(f.key.get() ^ u64::from(draws).wrapping_mul(0x9e37_79b9_7f4a_7c15)));
    STATE.now.set(now);
    if STATE.rows.get() != 0 {
        count_row(f, exit, draws);
    }
}

/// Option 1: an outermost unkeyed scope ran on the natural word; its row is census evidence only, outside every
/// tally.
pub fn count_unkeyed(f: &Frame, exit: u64) {
    if STATE.rows.get() == 0 {
        return;
    }
    STATE.unkeyed_rows.bump();
    count_row(f, exit, steps(f.seed.get(), exit));
}
