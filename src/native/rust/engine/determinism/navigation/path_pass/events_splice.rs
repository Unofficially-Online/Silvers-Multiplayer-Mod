//! Step 3, after the key stage: the agents' events into X4's command queue in the map's order (ascending runtime
//! ID), under the queue's lock; the lock made a read lock (C: ppass_event_order, ppass_splice, ppass_keyed).
use core::mem::offset_of;

use x4::data::event_system;
use x4::sync::X4Lock;
use x4::{Address, Ordering, image};

use super::c_api;
use super::lock_take::downgrade;
use super::state::STATE;
use super::types::{
    EVENTS, Event, LIST_SIZE, List, MANAGER_LOCK, NODE_NEXT, NODE_PREV, OBJECT, OBJECT_ID, TASK_LIST, Task,
};

/// C's ppass_event_order: by runtime ID, then by task.
fn event_order(p: &Event, q: &Event) -> i32 {
    if p.key != q.key {
        if p.key < q.key { -1 } else { 1 }
    } else if p.task < q.task {
        -1
    } else {
        i32::from(p.task > q.task)
    }
}

/// The node at `node`'s `field`.
fn link(node: Address, field: usize) -> Address {
    Address::new(node.offset(field).load_plain::<usize>())
}

/// `node`'s `field` set to `to`.
fn set_link(node: Address, field: usize, to: Address) {
    node.offset(field).store_plain::<usize>(to.value());
}

/// Task `task`'s list (all nodes) moved to the end of the command queue `queue`; the list empty again.
fn move_list(list: Address, queue: Address) {
    let size = list.offset(LIST_SIZE).load_plain::<u64>();
    STATE.counts.events_sum.set(STATE.counts.events_sum.get().wrapping_add(size));
    let mine = link(list, offset_of!(List, head));
    let first = link(mine, NODE_NEXT);
    let last = link(mine, NODE_PREV);
    let end = link(queue, offset_of!(List, head));
    let tail = link(end, NODE_PREV);
    set_link(tail, NODE_NEXT, first);
    set_link(first, NODE_PREV, tail);
    set_link(last, NODE_NEXT, end);
    set_link(end, NODE_PREV, last);
    set_link(mine, NODE_NEXT, mine);
    set_link(mine, NODE_PREV, mine);
    let queued = queue.offset(LIST_SIZE);
    queued.store_plain::<u64>(queued.load_plain::<u64>().wrapping_add(size));
    list.offset(LIST_SIZE).store_plain::<u64>(0);
}

/// The tasks with events, keyed by their agents' runtime IDs, into `events`; their count. More than the table
/// holds: the first EVENTS in task order (counted as a failure).
fn collect(events: &mut [Event]) -> usize {
    let mut n = 0;
    for i in 0..c_api::task_count() {
        let task = c_api::task_at(i);
        if task.offset(TASK_LIST + LIST_SIZE).load_plain::<u64>() == 0 {
            continue;
        }
        if n == EVENTS {
            c_api::fail(c"pass_events");
            break;
        }
        let agent = Address::new(task.offset(offset_of!(Task, agent)).load_plain::<usize>());
        let object = agent.offset(OBJECT).load_plain::<usize>();
        let key = if object == 0 { 0 } else { Address::new(object).offset(OBJECT_ID).load_plain::<u64>() };
        events[n] = Event { key, task: i, pad: 0 };
        n += 1;
    }
    n
}

/// The events of step 2 into the command queue, ascending runtime ID, under X4's lock (C: ppass_splice).
fn splice() {
    STATE.events.with_mut(|events| {
        let n = collect(events);
        let events = &mut events[..n];
        if n > 1 {
            x4::crt::sort(events, event_order);
        }
        let queue = image::address(event_system::global::COMMAND_QUEUE.rva);
        X4Lock::at(image::address(event_system::global::COMMAND_QUEUE_LOCK.rva)).plain(|| {
            c_api::queue_dirty();
            for event in events.iter() {
                move_list(c_api::task_at(event.task).offset(TASK_LIST), queue);
            }
        });
    });
}

/// path_parallel's pass, every key piece done (`fault`: one of them faulted), the write lock held: the events
/// spliced; true: go on with the read lock held.
pub fn keyed(fault: bool) -> bool {
    splice();
    if fault {
        c_api::fail(c"pass_agent");
        return false;
    }
    if STATE.wrong.load(Ordering::SeqCst) != 0 {
        STATE.counts.moved.bump();
        return false;
    }
    downgrade(c_api::manager().offset(MANAGER_LOCK));
    true
}
