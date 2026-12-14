//! UpdateBatch's bookkeeping, replayed on the pathing thread around the groups (C: ppar_splice_all,
//! ppar_walk_check, ppar_readers_enter, ppar_readers_leave, ppar_barrier, ppar_run_inline): every task's command
//! list into X4's queue in the inline order, the batches walked again to see none changed, the view cache's
//! reader registration, the barrier's count down; and the fallback that runs a pass as the inline mode does.
use core::ffi::c_void;
use core::mem::offset_of;

use x4::c::slice_mut;
use x4::data::{
    component, component_view_cache, event_system, pathing_batch, pathing_list_node, pathing_manager,
    thread_state,
};
use x4::guard::{self, Filter};
use x4::mem::prefetch;
use x4::sync::X4Lock;
use x4::thread::Handle;
use x4::{Address, gate, image, lockstep};

use super::c_api;
use super::groups_run::ThreadContext;
use super::keyed_turns::rank_order;
use super::lists_walk::{BATCH_MEMBERS, NODE_NEXT};
use super::state::STATE;
use super::tables_make::{fail_at, id, job, task, task_at, tls_here};
use super::types::{List, Node, Rank, TRAVEL_DOMAIN, Task, UpdateFn};

/// How far ahead the walk check asks for a task's node (6 Dec: the chain's misses, up to 1 ms of 19,800
/// agents).
const CHECK_AHEAD: u32 = 16;

/// The pointer at `at`.
fn pointer(at: Address) -> Address {
    Address::new(at.load_plain::<usize>())
}

/// The list at `list` (all its nodes) moved to the end of the command queue `queue`; the list empty again.
fn move_list(list: Address, queue: Address) {
    let size = list.offset(offset_of!(List, size)).load_plain::<u64>();
    let mine = pointer(list.offset(offset_of!(List, head)));
    let first = pointer(mine.offset(offset_of!(Node, next)));
    let last = pointer(mine.offset(offset_of!(Node, prev)));
    let end = pointer(queue.offset(offset_of!(List, head)));
    let tail = pointer(end.offset(offset_of!(Node, prev)));
    tail.offset(offset_of!(Node, next)).store_plain::<usize>(first.value());
    first.offset(offset_of!(Node, prev)).store_plain::<usize>(tail.value());
    last.offset(offset_of!(Node, next)).store_plain::<usize>(end.value());
    end.offset(offset_of!(Node, prev)).store_plain::<usize>(last.value());
    mine.offset(offset_of!(Node, next)).store_plain::<usize>(mine.value());
    mine.offset(offset_of!(Node, prev)).store_plain::<usize>(mine.value());
    let queued = queue.offset(offset_of!(List, size));
    queued.store_plain::<u64>(queued.load_plain::<u64>().wrapping_add(size));
    list.offset(offset_of!(List, size)).store_plain::<u64>(0);
}

/// X4's command queue and its lock; `body` runs with the lock held and the queue marked dirty.
fn with_queue(body: impl FnOnce(Address)) {
    let queue = image::address(event_system::global::COMMAND_QUEUE.rva);
    X4Lock::at(image::address(event_system::global::COMMAND_QUEUE_LOCK.rva)).plain(|| {
        c_api::queue_dirty();
        body(queue);
    });
}

/// Rank `n` of the splice (C's `&ppar_ranks[n]`).
fn rank_at(n: u32) -> Address {
    Address::new(STATE.tables.ranks.get() as usize).offset(n as usize * size_of::<Rank>())
}

/// Every task's list into the command queue, in the inline order (keyed: by key), under X4's lock (the batch
/// job's splice).
pub fn splice_all() {
    with_queue(|queue| {
        let mut n = 0u32;
        for i in 0..STATE.ntasks.get() {
            if task(i).list.size != 0 {
                rank_at(n).offset(offset_of!(Rank, id)).store_plain::<u64>(id(i));
                rank_at(n).offset(offset_of!(Rank, task)).store_plain::<u32>(i);
                n += 1;
            }
        }
        if STATE.now.get() != 0 {
            x4::crt::sort(slice_mut(STATE.tables.ranks.get(), n as usize), rank_order);
        }
        STATE.timings.spliced.set(n);
        for r in 0..n {
            let t = rank_at(r).offset(offset_of!(Rank, task)).load_plain::<u32>();
            move_list(task_at(t).offset(offset_of!(Task, list)), queue);
        }
    });
}

/// Every batch's members walked again as UpdateBatch walked them: true when no batch changed during the pass
/// (a fault: changed).
pub fn walk_check() -> bool {
    guard::catch(Filter::Any, || {
        for b in 0..STATE.pass_batches.get() as usize {
            let j = job(b);
            let batch = Address::new(j.batch);
            let sentinel = pointer(batch.offset(pathing_batch::proposed::SENTINEL));
            let mut node = Address::new(j.start);
            if batch.offset(BATCH_MEMBERS).load_plain::<u64>() != j.members {
                return false;
            }
            for i in 0..j.count {
                if node.value() == sentinel.value() {
                    node = pointer(sentinel.offset(NODE_NEXT));
                }
                let k = task(j.first + i);
                if i + CHECK_AHEAD < j.count {
                    prefetch(pointer(task_at(j.first + i + CHECK_AHEAD).offset(offset_of!(Task, node))));
                }
                if node.value() != k.node
                    || pointer(node.offset(pathing_list_node::proposed::AGENT)).value() != k.agent
                {
                    return false;
                }
                node = pointer(node.offset(NODE_NEXT));
            }
        }
        true
    })
    .unwrap_or(false)
}

/// UpdateBatch's view cache reader registration (0xeaecec..0xeaed35): a reader more while there are readers,
/// else under the cache's lock.
pub fn readers_enter() {
    let readers = image::address(component_view_cache::global::READERS.rva);
    let mut n = readers.load_plain::<i32>();
    while n != 0 {
        if readers.compare_exchange_i32(n, n.wrapping_add(1)) == n {
            return;
        }
        n = readers.load_plain::<i32>();
    }
    X4Lock::at(image::address(component_view_cache::global::LOCK.rva)).plain(|| {
        readers.increment_i32();
    });
}

/// UpdateBatch's reader release (0xeaeea5..0xeaeebe): the last reader sets the cache's event.
pub fn readers_leave() {
    if image::address(component_view_cache::global::READERS.rva).decrement_i32() == 0 {
        let event = image::address(component::global::VIEW_CACHE_NO_READERS_EVENT.rva);
        if let Some(event) = Handle::from_raw(event.load_plain::<*mut c_void>()) {
            event.set();
        }
    }
}

/// UpdateBatch's tail once per recorded batch (0xeaee60..0xeaee9e): the manager's pending jobs counted down
/// under its lock, the barrier released at 0.
pub fn barrier(manager: Address, batches: u32) {
    X4Lock::at(manager.offset(pathing_manager::JOBS_LOCK)).plain(|| {
        let jobs = manager.offset(pathing_manager::JOBS_PENDING);
        for _ in 0..batches {
            let pending = jobs.load_plain::<i32>();
            if pending != 0 {
                jobs.store_plain::<i32>(pending.wrapping_sub(1));
                if pending == 1
                    && let Some(barrier) =
                        Handle::from_raw(manager.offset(pathing_manager::BARRIER).load_plain::<*mut c_void>())
                {
                    barrier.release(1);
                }
            }
        }
    });
}

/// X4's UpdateBatch, or a test's.
fn update_batch() -> Option<UpdateFn> {
    STATE.tests.update.get().or_else(|| Some(pathing_manager::function::UPDATE_BATCH.as_c_fn::<UpdateFn>()))
}

/// A pass the walk could not lay out, run as the inline mode runs it: batch after batch with X4's UpdateBatch
/// (its tail counts the barrier down), each list spliced after its batch; counted (inline=), no stop.
pub fn run_inline(manager: Address, n: u32) {
    let tls = tls_here();
    if tls.is_null() || STATE.tables.task_heads.get().is_null() {
        fail_at(c"inline");
        barrier(manager, n);
        return;
    }
    STATE.timings.inline_passes.bump();
    if STATE.keyed.get() != 0 {
        fail_at(c"keyed_inline");
    }
    let Some(update) = update_batch() else {
        return;
    };
    for b in 0..n as usize {
        let j = job(b);
        let head = Address::new(STATE.tables.task_heads.get() as usize).offset(b * size_of::<Node>());
        head.offset(offset_of!(Node, next)).store_plain::<usize>(head.value());
        head.offset(offset_of!(Node, prev)).store_plain::<usize>(head.value());
        let mut list = List { head: head.value(), size: 0 };
        let key = lockstep::seed(TRAVEL_DOMAIN, gate::tick(), u64::from(j.ordinal), 0, 0, 0);
        let batch = Address::new(j.batch);
        let saved = ThreadContext::save(tls);
        guard::finally(
            || {
                ThreadContext::clear(tls);
                tls.offset(thread_state::RNG_STATE).store_plain::<u64>(key);
                let kind = batch.load_plain::<u8>();
                update(manager.as_c().cast(), (&raw mut list).cast(), batch.offset(8).as_c().cast(), kind);
            },
            || saved.restore(tls),
        );
        with_queue(|queue| {
            if list.size != 0 {
                move_list(Address::new((&raw mut list) as usize), queue);
            }
        });
    }
    STATE.timings.last_tick.set(gate::tick());
    STATE.timings.passes.bump();
    STATE.timings.batches.set(STATE.timings.batches.get().wrapping_add(u64::from(n)));
}
