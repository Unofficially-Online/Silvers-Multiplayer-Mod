//! The agent map (open addressing, agent -> task, each slot stamped with the pass's epoch) and the union-find
//! of the groups (C: ppar_find, ppar_union, ppar_slot_of, ppar_map_put, ppar_map_get). Pathing thread.
use x4::{Address, lockstep};

use super::state::STATE;
use super::types::Slot;

/// Entry `x` of the union-find table.
fn parent(x: u32) -> u32 {
    Address::new(STATE.tables.parent.get() as usize).offset(x as usize * size_of::<u32>()).load_plain::<u32>()
}

/// Entry `x` of the union-find table set to `p`.
fn set_parent(x: u32, p: u32) {
    let at = Address::new(STATE.tables.parent.get() as usize).offset(x as usize * size_of::<u32>());
    at.store_plain::<u32>(p);
}

/// The root of `x`'s set, the path halved on the way.
pub fn find(mut x: u32) -> u32 {
    while parent(x) != x {
        set_parent(x, parent(parent(x)));
        x = parent(x);
    }
    x
}

/// The sets of `a` and `b` joined; the smaller index is the root (deterministic).
pub fn union(a: u32, b: u32) {
    let a = find(a);
    let b = find(b);
    if a == b {
        return;
    }
    if a < b {
        set_parent(b, a);
    } else {
        set_parent(a, b);
    }
}

/// The agent's first slot.
pub fn slot_of(agent: usize) -> u32 {
    (lockstep::mix(agent as u64) as u32) & STATE.map_mask.get()
}

/// Slot `s`'s record in the map.
pub fn slot_at(s: u32) -> Address {
    Address::new(STATE.tables.map.get() as usize).offset(s as usize * size_of::<Slot>())
}

/// The agent's task noted; an agent already in the map keeps its first task (the walk check refuses such a
/// pass).
pub fn map_put(agent: usize, task: u32) {
    let mask = STATE.map_mask.get();
    let epoch = STATE.map_epoch.get();
    let mut s = slot_of(agent);
    for _ in 0..=mask {
        let at = slot_at(s);
        let slot = at.load_plain::<Slot>();
        if slot.epoch != epoch {
            at.store_plain(Slot { agent, task, epoch });
            return;
        }
        if slot.agent == agent {
            return;
        }
        s = (s + 1) & mask;
    }
}

/// The agent's task in this pass's map, or None.
pub fn map_get(agent: usize) -> Option<u32> {
    let mask = STATE.map_mask.get();
    let epoch = STATE.map_epoch.get();
    let mut s = slot_of(agent);
    for _ in 0..=mask {
        let slot = slot_at(s).load_plain::<Slot>();
        if slot.epoch != epoch {
            return None;
        }
        if slot.agent == agent {
            return Some(slot.task);
        }
        s = (s + 1) & mask;
    }
    None
}
