//! Iterate the outer definition tree and inner voice trees under one shared traversal budget.
use x4::Address;
use x4::data::{sound_manager, x4_map, x4_tree_node as node};

use super::types::{Totals, Voice, WALK_LIMIT};
use super::{voice, x4_needs};

/// Follow at most 64 links in either direction. An unreadable or cyclic branch ends that tree.
fn successor(mut at: Address, header: Address) -> Option<Address> {
    let mut right = at.offset(node::RIGHT).read::<Address>()?;
    if !right.is_null() {
        for _ in 0..64 {
            let left = right.offset(node::LEFT).read::<Address>()?;
            if left.is_null() {
                return Some(right);
            }
            right = left;
        }
        return None;
    }
    for _ in 0..64 {
        let parent = at.offset(node::PARENT).read::<Address>()?;
        if parent.is_null() {
            return None;
        }
        if parent == header || parent.offset(node::LEFT).read::<Address>()? == at {
            return Some(parent);
        }
        at = parent;
    }
    None
}

/// Retain the first minimum on a tie. An equal newcomer never displaces an existing voice.
fn offer(voices: &mut [Voice], totals: &mut Totals, record: Voice) {
    totals.walked += 1;
    if !(7..=9).contains(&record.state) {
        return;
    }
    totals.playing += 1;
    if totals.kept < voices.len() {
        voices[totals.kept] = record;
        totals.kept += 1;
    } else if !voices.is_empty() {
        let mut low = 0;
        for i in 1..voices.len() {
            if voices[i].eff < voices[low].eff {
                low = i;
            }
        }
        if record.eff > voices[low].eff {
            voices[low] = record;
        }
    }
}

/// Count failed records individually. An unreadable inner header costs exactly one failure.
fn group(header: Address, table: Address, out: &mut [Voice], totals: &mut Totals, steps: &mut usize) {
    let Some(mut inner) = header.offset(x4_map::FIRST).read::<Address>() else {
        totals.bad += 1;
        return;
    };
    while !inner.is_null() && inner != header && *steps < WALK_LIMIT {
        *steps += 1;
        let record = inner.offset(node::KEY).read::<Address>().and_then(|at| voice::read(at, table));
        match record {
            Some(record) => offer(out, totals, record),
            None => totals.bad += 1,
        }
        let Some(next) = successor(inner, header) else { return };
        inner = next;
    }
}

/// Descending strict comparisons preserve equal gains and the native treatment of unordered floats.
fn rank(voices: &mut [Voice]) {
    for i in 1..voices.len() {
        let mut j = i;
        while j > 0 && voices[j].eff > voices[j - 1].eff {
            voices.swap(j, j - 1);
            j -= 1;
        }
    }
}

/// Count the missing outer sentinel only when the walk actually ends on a null pointer.
pub fn walk(manager: Address, table: Address, out: &mut [Voice]) -> Totals {
    let mut totals = Totals::default();
    let mut steps = 0;
    let header = manager.offset(sound_manager::proposed::VOICE_TREE);
    let mut outer = header.offset(x4_map::FIRST).read::<Address>().unwrap_or(Address::NULL);
    while !outer.is_null() && outer != header && steps < WALK_LIMIT {
        steps += 1;
        group(outer.offset(x4_needs::INNER), table, out, &mut totals, &mut steps);
        outer = successor(outer, header).unwrap_or(Address::NULL);
    }
    if outer.is_null() {
        totals.bad += 1;
    }
    rank(&mut out[..totals.kept]);
    totals
}
