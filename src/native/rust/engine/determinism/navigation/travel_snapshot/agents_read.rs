//! Both batch vectors and the fresh list, under the same exception boundary as tsnap_snapshot.
use x4::Address;
use x4::c::Word;
use x4::data::{component, navigation_agent, pathing_batch, pathing_batch_node, pathing_manager};
use x4::guard::{Filter, Scope, catch_scope};
use x4::lockstep::mix;
use x4::mem::prefetch;

use super::c_api;
use super::state::STATE;
use super::types::{CAPACITY, KEY_CREATED, KEY_NONE, Receipt};
use super::x4_needs::{FLAG, PAD, VECTORS};

/// How far ahead the previous pass predicts the agent addresses.
const AHEAD: u32 = 8;

/// Read a list link inside the snapshot guard.
fn next(scope: &Scope, node: Address) -> Address {
    scope.read(node.offset(pathing_batch_node::proposed::NEXT.offset))
}

/// Remember this node even if the subsequent agent read faults, then prefetch the old walk's addresses.
fn remember(k: u32, node: Address) {
    if (k as usize) < CAPACITY {
        let mut entry = STATE.sequence.at(k as usize);
        entry.node = node;
        STATE.sequence.set_at(k as usize, entry);
    }
    let ahead = k.wrapping_add(AHEAD);
    if ahead < c_api::seq_count.get() {
        let old = STATE.sequence.at(ahead as usize);
        prefetch(old.node);
        prefetch(old.agent.offset(navigation_agent::COMPONENT));
        prefetch(old.agent.offset(FLAG));
        prefetch(old.agent.offset(PAD));
        if !old.object.is_null() {
            prefetch(old.object);
        }
    }
}

/// Resolve the portable key using the old entry, then replace its identity for the next walk.
fn identity(k: usize, agent: Address, object: Address, runtime: u64) -> (u64, u32) {
    let mut klass = KEY_NONE;
    if k >= CAPACITY {
        if runtime == 0 {
            return (0, klass);
        }
        c_api::lookups.set(c_api::lookups.get().wrapping_add(1));
        return (c_api::world_identity_key(runtime, &mut klass), klass);
    }

    let mut entry = STATE.sequence.at(k);
    let mut sealed = 0;
    let saved = if runtime == 0 {
        entry.generation = 0;
        0
    } else {
        let key = c_api::saved(&entry, agent, object, runtime, &mut klass, &mut sealed);
        entry.saved = key;
        entry.klass = klass as u16;
        entry.generation = c_api::generation.get();
        key
    };
    entry.agent = agent;
    entry.object = object;
    entry.runtime = runtime;
    entry.sealed_miss = sealed;
    STATE.sequence.set_at(k, entry);
    (saved, klass)
}

/// Add with C's unsigned wrap, including a write when the increment is zero.
fn add(word: Word<u64>, amount: u64) {
    word.set(word.get().wrapping_add(amount));
}

/// Copy the live byte before reading the runtime ID, then accumulate the order-independent receipt.
fn copy_agent(scope: &Scope, node: Address, k: u32, out: &Receipt) -> Option<()> {
    let agent = scope.read::<Address>(node.offset(pathing_batch_node::proposed::AGENT.offset));
    if agent.is_null() {
        return None;
    }
    remember(k, node);
    let object = scope.read::<Address>(agent.offset(navigation_agent::COMPONENT));
    let flag = scope.read::<u8>(agent.offset(FLAG));
    agent.offset(PAD).store_plain(flag);
    let runtime = if object.is_null() { 0 } else { scope.read(object.offset(component::RUNTIME_ID.offset)) };
    let (saved, klass) = identity(k as usize, agent, object, runtime);
    let on = u64::from(flag != 0);
    if klass == KEY_CREATED {
        add(out.hash, mix(mix(saved).wrapping_add(on)));
        c_api::walk_created.set(c_api::walk_created.get().wrapping_add(1));
    } else if saved != 0 {
        add(out.hash, mix(saved.wrapping_mul(2).wrapping_add(on)));
    } else {
        add(out.unmapped, 1);
        add(out.unmapped_flagged, on);
    }
    add(out.agents, 1);
    add(out.flagged, on);
    Some(())
}

/// Follow exactly the declared member count and require the sentinel immediately afterwards.
fn batch_members(scope: &Scope, batch: Address, mut k: u32, out: &Receipt) -> Option<u32> {
    let members = scope.read::<u64>(batch.offset(pathing_batch::proposed::MEMBER_COUNT));
    let sentinel = scope.read::<Address>(batch.offset(pathing_batch::proposed::SENTINEL));
    if sentinel.is_null() || members > CAPACITY as u64 {
        return None;
    }
    let mut node = next(scope, sentinel);
    for _ in 0..members {
        if node == sentinel {
            return None;
        }
        copy_agent(scope, node, k, out)?;
        k = k.wrapping_add(1);
        node = next(scope, node);
    }
    (node == sentinel).then_some(k)
}

/// Walk the manager's two vectors in order, rejecting a backwards or partial batch range.
fn batches(scope: &Scope, manager: Address, out: &Receipt) -> Option<u32> {
    let stride = pathing_batch::proposed::SIZE as usize;
    let mut k = 0;
    for (start, limit) in VECTORS {
        let mut batch = scope.read::<Address>(manager.offset(start));
        let end = scope.read::<Address>(manager.offset(limit));
        let bytes = end.value().checked_sub(batch.value())?;
        if !bytes.is_multiple_of(stride) {
            return None;
        }
        while batch.value() < end.value() {
            k = batch_members(scope, batch, k, out)?;
            batch = batch.offset(stride);
        }
    }
    Some(k)
}

/// Read the fresh sentinel even on a malformed batch, then follow at most one cacheful of fresh agents.
fn all_agents(scope: &Scope, manager: Address, out: &Receipt) -> Option<u32> {
    let batched = batches(scope, manager, out);
    let sentinel = scope.read::<Address>(manager.offset(pathing_manager::UNASSIGNED_LIST));
    let mut k = batched?;
    if sentinel.is_null() {
        return None;
    }
    let mut node = next(scope, sentinel);
    let mut count = 0;
    while node != sentinel {
        if count >= CAPACITY || node.is_null() {
            return None;
        }
        copy_agent(scope, node, k, out)?;
        k = k.wrapping_add(1);
        add(out.fresh, 1);
        count += 1;
        node = next(scope, node);
    }
    Some(k)
}

/// Advance the identity epoch outside the guard and invalidate prefetch on any incomplete walk.
pub fn walk(manager: Address, out: &Receipt) -> bool {
    c_api::walk_created.set(0);
    c_api::id_epoch();
    let result = catch_scope(Filter::Any, |scope| all_agents(scope, manager, out));
    let count = result.ok().flatten();
    c_api::seq_count.set(count.unwrap_or(0).min(CAPACITY as u32));
    count.is_some()
}
