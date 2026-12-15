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

/// Extend both wake histories for a completed step. Empty steps leave both digests intact.
fn wake_keys(t: &Tally, wakes: u64, ai: u64) -> (u64, u64) {
    if t.entries == 0 {
        return (wakes, ai);
    }
    let mut h = mix(t.tick ^ (u64::from(t.phase) << 56));
    for i in SOURCE_EXEC..SOURCES {
        h = mix(h ^ ((u64::from(t.src[i as usize]) << 8) | u64::from(i)));
    }
    let ai =
        if t.exec_outer != 0 { mix(ai ^ mix(t.tick ^ t.exec_keyset) ^ u64::from(t.exec_outer)) } else { ai };
    (mix(wakes ^ mix(h ^ t.keyset)), ai)
}

/// Remember the last step that contributed to each digest.
pub fn wake_fold(t: &Tally) {
    if t.entries == 0 {
        return;
    }
    let (wakes, ai) = wake_keys(t, STATE.wake_digest.get(), STATE.ai_digest.get());
    STATE.wake_digest.set(wakes);
    STATE.wake_steps.set(STATE.wake_steps.get().wrapping_add(1));
    STATE.wake_last.set(*t);
    if t.exec_outer != 0 {
        STATE.ai_digest.set(ai);
        STATE.ai_steps.set(STATE.ai_steps.get().wrapping_add(1));
        STATE.ai_last.set(*t);
    }
}

/// Detect a wake that moved one step even when its final count matches.
#[test]
fn a_shifted_ai_wake_changes_both_digests_after_counts_reconverge() {
    let history = |at| {
        let mut digests = (0, 0);
        for tick in 100..=110 {
            let mut t = Tally::ZERO;
            t.tick = tick;
            t.phase = 3;
            t.entries = 2;
            t.src[6] = 2;
            t.keyset = mix(tick * 7);
            if tick == at {
                t.entries += 1;
                t.src[SOURCE_EXEC as usize] = 1;
                t.exec_outer = 1;
                t.exec_keyset = mix(0x6197_6b06);
                t.keyset = t.keyset.wrapping_add(t.exec_keyset);
            }
            digests = wake_keys(&t, digests.0, digests.1);
        }
        digests
    };
    let a = history(105);
    let b = history(106);
    assert_eq!(a, history(105));
    assert_ne!(a.0, b.0);
    assert_ne!(a.1, b.1);
    assert_eq!(a, wake_keys(&Tally::ZERO, a.0, a.1));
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
        wake_fold(&now);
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

/// The desync ring retains outer AI runs that consumed random words.
fn draw_entry(draws: u32, source: u32, state: u32, kind: u32) -> bool {
    draws != 0 && source == SOURCE_EXEC && state == STATE_OUTER && kind == KIND_AI
}

/// Include only outer AI runs which consumed at least one draw.
#[test]
fn draw_ring_excludes_nested_scopes_and_empty_runs() {
    assert!(draw_entry(11, SOURCE_EXEC, STATE_OUTER, KIND_AI));
    assert!(!draw_entry(0, SOURCE_EXEC, STATE_OUTER, KIND_AI));
    assert!(!draw_entry(5, SOURCE_EXEC, STATE_CHILD, KIND_AI));
    assert!(!draw_entry(5, SOURCE_EVENT, STATE_OUTER, KIND_AI));
    assert!(!draw_entry(5, SOURCE_EXEC, STATE_OUTER, KIND_MD));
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
    if f.source.get() == SOURCE_EXEC && f.state.get() == STATE_OUTER {
        now.exec_outer = now.exec_outer.wrapping_add(1);
        now.exec_keyset = now.exec_keyset.wrapping_add(mix(f.key.get()));
    }
    now.drawset =
        now.drawset.wrapping_add(mix(f.key.get() ^ u64::from(draws).wrapping_mul(0x9e37_79b9_7f4a_7c15)));
    STATE.now.set(now);
    if STATE.rows.get() != 0
        || (STATE.draw_ring.get() != 0 && draw_entry(draws, f.source.get(), f.state.get(), f.id.kind.get()))
    {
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
