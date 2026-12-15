//! Step 3 of the walk, on the pathing thread once every key piece is done (C: ppar_walk_finish,
//! ppar_make_schedule): the map in task order (an agent in two batches keeps its first task; the walk check
//! refuses such a pass), the unkeyed agents of each batch joined, the batches' order hashes, every formation
//! member with its leader when the leader is in the pass, the keyed turns' cheap flags, the groups; then the
//! schedule.
use core::mem::offset_of;

use x4::mem::prefetch;
use x4::{Address, os};

use super::c_api;
use super::keyed_turns::keyed_cheap;
use super::map_find::{find, map_get, map_put, slot_at, slot_of, union};
use super::state::STATE;
use super::tables_make::{id, task, task_at, us};
use super::types::{Group, MAP, ORDER_REVERSE, ORDER_SIZE, Slot, Task};

/// FNV-1a's offset basis.
const FNV_BASIS: u64 = 0xcbf2_9ce4_8422_2325;
/// FNV-1a's prime.
const FNV_PRIME: u64 = 0x0100_0000_01b3;
/// The map's smallest size.
const MAP_SMALLEST: u32 = 1024;
/// How far ahead the map's slots are asked for.
const MAP_AHEAD: u32 = 8;

/// FNV-1a over `bytes` from `hash` (C's path_det_fnv).
fn fnv(mut hash: u64, bytes: &[u8]) -> u64 {
    for &b in bytes {
        hash ^= u64::from(b);
        hash = hash.wrapping_mul(FNV_PRIME);
    }
    hash
}

/// Entry `i` of a u32 table.
fn word(base: *mut u32, i: u32) -> Address {
    Address::new(base as usize).offset(i as usize * size_of::<u32>())
}

/// Group `g`'s record.
fn group_at(g: u32) -> Address {
    Address::new(STATE.tables.groups.get() as usize).offset(g as usize * size_of::<Group>())
}

/// The map sized for `t` tasks, its epoch moved on (every slot empty again when the epoch wraps).
fn map_open(t: u32) {
    let mut size = MAP_SMALLEST;
    while size < 2 * t && (size as usize) < MAP {
        size <<= 1;
    }
    STATE.map_mask.set(size - 1);
    let epoch = STATE.map_epoch.get().wrapping_add(1);
    STATE.map_epoch.set(epoch);
    if epoch == 0 {
        for s in 0..MAP as u32 {
            slot_at(s).store_plain(Slot { agent: 0, task: 0, epoch: 0 });
        }
        STATE.map_epoch.set(1);
    }
}

/// Every task in the map; each unkeyed task (or all when actor_all is off) joined to its batch's first one;
/// their count.
fn map_and_unkeyed(t: u32) -> u64 {
    let all = c_api::actor_all_on() != 0;
    let mut unmapped = 0;
    for i in 0..t {
        if i + MAP_AHEAD < t {
            prefetch(slot_at(slot_of(task_at(i + MAP_AHEAD).load_plain::<usize>())));
        }
        let k = task(i);
        word(STATE.tables.parent.get(), i).store_plain::<u32>(i);
        map_put(k.agent, i);
        if k.mapped == 0 || !all {
            let b = usize::from(k.batch);
            let mut j = STATE.jobs.at(b);
            unmapped += 1;
            if j.unmapped_first == u32::MAX {
                j.unmapped_first = i;
                STATE.jobs.set_at(b, j);
            } else {
                union(j.unmapped_first, i);
            }
        }
    }
    unmapped
}

/// Each batch's hash of its keys, and the pass's hash of the batches.
fn batch_hashes() -> u64 {
    let mut hash = FNV_BASIS;
    for b in 0..STATE.pass_batches.get() as usize {
        let mut j = STATE.jobs.at(b);
        let mut bh = FNV_BASIS;
        for i in 0..j.count {
            bh = fnv(bh, &id(j.first + i).to_le_bytes());
        }
        j.hash = bh;
        STATE.jobs.set_at(b, j);
        hash = fnv(hash, &j.ordinal.to_le_bytes());
        hash = fnv(hash, &bh.to_le_bytes());
    }
    hash
}

/// Every formation member joined with its leader in the pass; the keyed turns' cheap flags; (members, full).
fn leaders_and_turns(t: u32) -> (u64, u32) {
    let leaders = STATE.tables.leaders.get();
    let (mut members, mut full) = (0u64, 0u32);
    for i in 0..t {
        let leader_agent = Address::new(leaders as usize).offset(i as usize * 8).load_plain::<usize>();
        let leader = if leader_agent != 0 { map_get(leader_agent) } else { None };
        if let Some(leader) = leader {
            union(i, leader);
            members += 1;
        }
        let k = task_at(i);
        if STATE.now.get() != 0 {
            let key = match leader {
                Some(leader) if id(leader) != 0 => id(leader),
                _ => id(i),
            };
            let batch = STATE.jobs.at(usize::from(task(i).batch)).batch;
            let kind = Address::new(batch).load_plain::<u8>();
            k.offset(offset_of!(Task, cheap)).store_plain::<u8>(keyed_cheap(key, kind));
        }
        full += u32::from(k.offset(offset_of!(Task, cheap)).load_plain::<u8>() == 0);
    }
    (members, full)
}

/// The groups: each root's tasks in the inline order (task index order), linked first..last; (groups,
/// largest).
fn groups_build(t: u32) -> (u32, u32) {
    let root_group = STATE.tables.root_group.get();
    let mut g = 0u32;
    for i in 0..t {
        let r = find(i);
        if r == i {
            word(root_group, i).store_plain::<u32>(g);
            let at = group_at(g);
            let mut group = at.load_plain::<Group>();
            group.first = i;
            group.last = i;
            group.count = 1;
            at.store_plain(group);
            g += 1;
            continue;
        }
        let at = group_at(word(root_group, r).load_plain::<u32>());
        let mut group = at.load_plain::<Group>();
        task_at(group.last).offset(offset_of!(Task, next)).store_plain::<u32>(i);
        group.last = i;
        group.count += 1;
        at.store_plain(group);
    }
    let largest = (0..g).map(|i| group_at(i).load_plain::<Group>().count).max().unwrap_or(0);
    (g, largest)
}

/// The walk finished: map, unions, hashes, leaders, turns and groups (always true: C's answer).
pub fn walk_finish() -> bool {
    let q0 = os::performance_counter();
    let t = STATE.ntasks.get();
    map_open(t);
    let unmapped = map_and_unkeyed(t);
    let hash = batch_hashes();
    let timings = &STATE.timings;
    timings.last_hash.set(hash);
    timings.last_unmapped.set(unmapped);
    let (members, full) = leaders_and_turns(t);
    timings.last_members.set(members);
    timings.last_full.set(full);
    super::dock_group::merge(t);
    let (g, largest) = groups_build(t);
    STATE.ngroups.set(g);
    timings.last_groups.set(g);
    timings.last_largest.set(largest);
    let q1 = os::performance_counter();
    timings.last_groups_us.set(us(q0, q1));
    timings.sum_groups_us.set(timings.sum_groups_us.get().wrapping_add(timings.last_groups_us.get()));
    true
}

/// The schedule: indices of the groups. Largest first balances the workers (a counting sort by size, then
/// index); forward and reverse (by first task) are the order tests. The order does not change the result.
pub fn make_schedule(order: i32) {
    let n = STATE.ngroups.get();
    let schedule = STATE.tables.schedule.get();
    if order != ORDER_SIZE {
        for i in 0..n {
            word(schedule, i).store_plain::<u32>(if order == ORDER_REVERSE { n - 1 - i } else { i });
        }
        return;
    }
    // the root map is free once the groups are built: it holds the counting sort's starts
    let start = STATE.tables.root_group.get();
    let largest = STATE.timings.last_largest.get();
    for d in 0..=largest {
        word(start, d).store_plain::<u32>(0);
    }
    let slot = |i: u32| largest - group_at(i).load_plain::<Group>().count;
    for i in 0..n {
        let s = word(start, slot(i));
        s.store_plain::<u32>(s.load_plain::<u32>() + 1);
    }
    let mut at = 0u32;
    for d in 0..=largest {
        let s = word(start, d);
        let c = s.load_plain::<u32>();
        s.store_plain::<u32>(at);
        at += c;
    }
    for i in 0..n {
        let s = word(start, slot(i));
        let place = s.load_plain::<u32>();
        word(schedule, place).store_plain::<u32>(i);
        s.store_plain::<u32>(place + 1);
    }
}
