//! Tally a completed walk after the target has resumed.
use core::sync::atomic::{AtomicU64, Ordering::Relaxed};

use super::c_api;
use super::frames_walk::LIMIT;
use super::modules_find::{entry, module_of, owner};
use super::state::STATE;
use super::types::{Bucket, Module, SITE, UNKNOWN};

/// A single worker writes each volatile total. Keep the load and store separate.
pub fn add(total: &AtomicU64, by: u64) {
    total.store(total.load(Relaxed).wrapping_add(by), Relaxed);
}

/// Probe forward from the mixed key. A full table discards the observation.
pub fn count_add(table: &[Bucket], key: u32, step: bool) {
    let mask = table.len().wrapping_sub(1);
    let mut at = c_api::mix(key) as usize & mask;
    for _ in 0..table.len() {
        let bucket = &table[at];
        if bucket.count.get() == 0 || bucket.key.get() == key {
            bucket.key.set(key);
            bucket.count.bump();
            if step {
                bucket.step.bump();
            }
            return;
        }
        at = (at + 1) & mask;
    }
    add(&STATE.totals.dropped, 1);
}

/// Add the first game function or call site from this sample.
pub fn inner_add(key: u32, step: bool) {
    count_add(&STATE.inner.counts, key, step);
}

/// Callees get consecutive small indices. The last index represents all excess functions.
fn leaf_index(offset: u32) -> u32 {
    let count = STATE.leaf_count.get();
    for i in 0..count {
        if STATE.leaves.at(i as usize) == offset {
            return i;
        }
    }
    if count < 255 {
        STATE.leaves.set_at(count as usize, offset);
        STATE.leaf_count.bump();
    }
    count
}

/// Find a gate function, using the instruction itself for a leaf with no unwind metadata.
fn gate_owner(module: Module, pc: usize, returned: bool) -> u32 {
    let lookup = pc.wrapping_sub(usize::from(returned));
    entry(module, lookup).map_or_else(|| (pc - module.base) as u32, |f| owner(module, f))
}

/// Count the innermost gate function before the first game frame and two distinct caller pairs.
fn gate_frames(pcs: &[usize], game: Module, gate: Module, step: bool) {
    let mut frames = pcs
        .iter()
        .copied()
        .enumerate()
        .take_while(|&(_, pc)| !game.contains(pc))
        .filter(|&(_, pc)| gate.contains(pc));
    let Some((i, pc)) = frames.next() else {
        return;
    };
    let mut callee = gate_owner(gate, pc, i != 0);
    let key = (callee & !SITE) | if i == 0 { 0 } else { SITE };
    count_add(&STATE.gate.counts, key, step);
    let mut pairs = 0;
    for (_, pc) in frames {
        let caller = gate_owner(gate, pc, true);
        if caller != callee {
            let key = (leaf_index(callee) << 24) | (caller & ((1 << 24) - 1));
            count_add(&STATE.callers.counts, key, step);
            callee = caller;
            pairs += 1;
            if pairs == 2 {
                break;
            }
        }
    }
}

/// Translate a running build's offset to the reference build. The high bit is reserved for call sites.
pub fn reference(rva: u32) -> u32 {
    let mapped = c_api::reference_offset(rva);
    if mapped < SITE as usize { mapped as u32 } else { 0 }
}

/// Classify the sampled instruction and record which named functions appeared at least once.
pub fn tally(pcs: &[usize], why: i32, step: bool) -> (u64, u32) {
    let totals = &STATE.totals;
    add(&totals.samples, 1);
    if step {
        add(&totals.step, 1);
    }
    let Some(&first) = pcs.first() else {
        add(&totals.unwalked, 1);
        return (0, 0);
    };
    add(&totals.walked, 1);
    add(&totals.frames, pcs.len() as u64);
    if why == LIMIT {
        add(&totals.truncated, 1);
    }
    let game_index = STATE.x4.get();
    let own = STATE.own.get();
    let leaf = match module_of(first) {
        UNKNOWN => &totals.leaf_unknown,
        index if index == game_index => &totals.leaf_x4,
        index if index == own => &totals.leaf_gate,
        _ => &totals.leaf_other,
    };
    add(leaf, 1);
    if game_index == UNKNOWN {
        return (0, 0);
    }
    let game = STATE.modules.at(game_index as usize);
    if own != UNKNOWN {
        gate_frames(pcs, game, STATE.modules.at(own as usize), step);
    }
    let mut seen = 0u64;
    let mut inner = None;
    for (i, &pc) in pcs.iter().enumerate() {
        if !game.contains(pc) {
            continue;
        }
        let lookup = pc.wrapping_sub(usize::from(i != 0));
        let function = entry(game, lookup).map_or(0, |f| reference(owner(game, f)));
        if inner.is_none() {
            let key = if i == 0 { function } else { SITE | reference((pc - game.base) as u32) };
            inner_add(key, step);
            inner = Some(key);
        }
        if function != 0 {
            for (k, mark) in STATE.marks.iter().enumerate() {
                if mark.rva.get() == function {
                    seen |= 1 << k;
                }
            }
        }
    }
    for (k, mark) in STATE.marks.iter().enumerate() {
        if seen & (1 << k) != 0 {
            mark.count.bump();
            if step {
                mark.step.bump();
            }
        }
    }
    (seen, inner.unwrap_or(0))
}
