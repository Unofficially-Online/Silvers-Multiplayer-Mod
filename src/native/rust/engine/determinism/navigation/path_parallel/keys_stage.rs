//! Step 2 of the walk, the key stage, on any thread of the pass (each task's own fields only): every task's
//! portable key, path_lean's class, its formation leader and its empty command list, through a pipeline of
//! prefetches LOOK tasks apart (the agent's lines, then its object's runtime ID and formation vector, then
//! the leader and the identity cache entry); and path_pass's tail stage, claimed the same way (C:
//! ppar_keys_range, ppar_keys_work, ppar_tail_work).
use core::mem::offset_of;

use x4::Address;
use x4::data::{formation, navigation_agent};
use x4::guard::{self, Filter};
use x4::mem::prefetch;

use super::c_api;
use super::state::STATE;
use super::tables_make::{fail_at, task_at};
use super::types::{LOOK, List, Node, Task, Token};

/// The pipeline's ring of per-task values (four stages of LOOK tasks).
const RING: usize = 4 * LOOK as usize;
/// The runtime ID in an object.
const OBJECT_ID: usize = 8;

/// The values one task carries through the pipeline.
struct Ring {
    /// Its object (0: none).
    object: [usize; RING],
    /// Its formation (0: none).
    formation: [usize; RING],
    /// Its runtime ID (0: none).
    runtime: [u64; RING],
    /// Its formation's members' vector start (0: no members).
    begin: [usize; RING],
}

/// A table entry of `T` at index `i` from the table's base pointer.
fn entry<T>(base: *mut T, i: u32) -> Address {
    Address::new(base as usize).offset(i as usize * size_of::<T>())
}

/// Stage 1 of task `s`: its agent's object and formation lines asked for.
fn stage_lines(s: u32) {
    let agent = Address::new(task_at(s).load_plain::<usize>());
    prefetch(agent.offset(navigation_agent::COMPONENT));
    prefetch(agent.offset(navigation_agent::FORMATION));
}

/// Stage 2 of task `i`: its object (read through actor_all) and formation; their lines asked for.
fn stage_object(ring: &mut Ring, i: u32) {
    let r = (i as usize) & (RING - 1);
    let agent = Address::new(task_at(i).load_plain::<usize>());
    let formation = agent.offset(navigation_agent::FORMATION).load_plain::<usize>();
    let object = c_api::actor_word(agent.offset(navigation_agent::COMPONENT)) as usize;
    ring.object[r] = object;
    ring.formation[r] = formation;
    if object != 0 {
        prefetch(Address::new(object).offset(OBJECT_ID));
    }
    if formation != 0 {
        prefetch(Address::new(formation).offset(formation::MEMBERS));
    }
}

/// Stage 3 of task `i`: its runtime ID (its identity entry asked for) and its formation's members' vector.
fn stage_runtime(ring: &mut Ring, i: u32) {
    let r = (i as usize) & (RING - 1);
    let object = ring.object[r];
    let runtime = if object != 0 { c_api::actor_word(Address::new(object).offset(OBJECT_ID)) } else { 0 };
    ring.runtime[r] = runtime;
    if runtime != 0 && STATE.tests.identity.get().is_none() {
        c_api::identity_prefetch(runtime);
    }
    let mut begin = 0;
    if ring.formation[r] != 0 {
        let members = Address::new(ring.formation[r]).offset(formation::MEMBERS);
        let b0 = members.load_plain::<usize>();
        let b1 = members.offset(8).load_plain::<usize>();
        if b0 != 0 && b1 > b0 {
            begin = b0;
            prefetch(Address::new(b0));
        }
    }
    ring.begin[r] = begin;
}

/// Stage 4 of task `i`: its key, class, leader and empty command list; path_pass's sync of the agent when the
/// pass is that module's.
fn stage_key(ring: &Ring, i: u32) {
    let r = (i as usize) & (RING - 1);
    let k = task_at(i);
    let agent = k.load_plain::<usize>();
    let tables = &STATE.tables;
    let identity = STATE.tests.identity.get();
    let mut klass = 0u32;
    let id = match identity {
        Some(identity) => identity(agent as *const u8),
        None if ring.runtime[r] != 0 => c_api::identity_key(ring.runtime[r], &raw mut klass),
        None => 0,
    };
    k.offset(offset_of!(Task, mapped)).store_plain::<u8>(u8::from(id != 0));
    entry(tables.ids.get(), i).store_plain::<u64>(id);
    entry(tables.klass.get(), i).store_plain::<u32>(if identity.is_some() { u32::MAX } else { klass });
    let leader = if ring.begin[r] != 0 { Address::new(ring.begin[r]).load_plain::<usize>() } else { 0 };
    entry(tables.leaders.get(), i).store_plain::<usize>(leader);
    let head = entry(tables.task_heads.get(), i);
    head.offset(offset_of!(Node, next)).store_plain::<usize>(head.value());
    head.offset(offset_of!(Node, prev)).store_plain::<usize>(head.value());
    let list = k.offset(offset_of!(Task, list));
    list.offset(offset_of!(List, head)).store_plain::<usize>(head.value());
    list.offset(offset_of!(List, size)).store_plain::<u64>(0);
    super::dock_group::key(i, Address::new(agent));
    if !c_api::pass_manager().is_null() {
        c_api::pass_agent(k.as_c().cast());
    }
}

/// Keys of tasks `lo..hi` (any thread of the pass); false: a fault (C's `__try`).
pub fn keys_range(lo: u32, hi: u32) -> bool {
    guard::catch(Filter::Any, || {
        let mut ring = Ring { object: [0; RING], formation: [0; RING], runtime: [0; RING], begin: [0; RING] };
        for s in lo..hi + 3 * LOOK {
            if s < hi {
                stage_lines(s);
            }
            if s >= lo + LOOK && s - LOOK < hi {
                stage_object(&mut ring, s - LOOK);
            }
            if s >= lo + 2 * LOOK && s - 2 * LOOK < hi {
                stage_runtime(&mut ring, s - 2 * LOOK);
            }
            if s >= lo + 3 * LOOK {
                stage_key(&ring, s - 3 * LOOK);
            }
        }
    })
    .is_ok()
}

/// A field of token `t` (C's `&t->field`).
fn field(t: Address, offset: usize) -> Address {
    t.offset(offset)
}

/// An interlocked read of a token's field (C's InterlockedCompareExchange(x, 0, 0)).
fn read(at: Address) -> i32 {
    at.compare_exchange_i32(0, 0)
}

/// The next piece of a stage claimed (C's InterlockedIncrement(next) - 1), or None when every piece is taken.
fn claim(t: Address, next: usize, chunks: usize) -> Option<(u32, u32)> {
    let c = field(t, next).increment_i32() - 1;
    if c >= read(field(t, chunks)) {
        return None;
    }
    let chunk = STATE.key_chunk.get();
    let lo = (c as u32).wrapping_mul(chunk);
    let n = STATE.ntasks.get();
    Some((lo, if lo + chunk < n { lo + chunk } else { n }))
}

/// Pieces of the key stage of `t`'s pass claimed until none is left (the pathing thread, every helper in
/// time).
pub fn keys_work(t: Address) {
    let mut saved = 0u64;
    let own = read(field(t, offset_of!(Token, own))) != 0;
    if own && c_api::stage_enter(&raw mut saved) == 0 {
        return; // no TLS block: the other threads take the pieces
    }
    while let Some((lo, hi)) = claim(t, offset_of!(Token, key_next), offset_of!(Token, key_chunks)) {
        if !keys_range(lo, hi) {
            // C's InterlockedExchange(&t->key_fault, 1): only ever set to 1 during the stage
            field(t, offset_of!(Token, key_fault)).compare_exchange_i32(0, 1);
        }
        field(t, offset_of!(Token, key_done)).increment_i32();
    }
    if own {
        c_api::stage_leave(saved);
    }
}

/// path_pass's last stage: every agent's count once every update is over, claimed like the key stage.
pub fn tail_work(t: Address) {
    while let Some((lo, hi)) = claim(t, offset_of!(Token, tail_next), offset_of!(Token, tail_chunks)) {
        if c_api::tail_range(lo, hi) == 0 {
            fail_at(c"pass_tail");
        }
        field(t, offset_of!(Token, tail_done)).increment_i32();
    }
}
