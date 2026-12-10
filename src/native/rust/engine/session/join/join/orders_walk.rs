//! PORD: X4's pathing manager keeps a list of queued Path orders that the frame's dispatch swaps out under its lock
//! and runs. A load queues orders the session's frame T ran long before. The saver counts the session's list at T,
//! the admission's end the joiner's; with native_gate_join_porders the joiner empties its list under the lock and
//! destroys every order. Both count the orders by class (the four commonest order vtables as 9.00 RVAs).
use x4::c::c_int;
use x4::data::{image as x4_image, path_order, pathing_manager, pathing_order_node, std_list, std_list_node};
use x4::{Address, image};

use super::c_api::reader;
use super::state::STATE;

/// Order classes counted (C's 4).
pub const CLASSES: usize = 4;

/// Our bound on the list's size and on the orders walked (a size above it: the list is not read).
const ORDERS_MAX: u64 = 100_000;

/// The order classes of one walk: vtables as 9.00 RVAs (0 = none yet) and their counts (C's v[4], n[4]).
#[derive(Clone, Copy, Default, Debug)]
pub struct Classes {
    /// The vtables, in the order first seen.
    pub vtables: [u32; CLASSES],
    /// How many orders of each.
    pub counts: [u32; CLASSES],
}

impl Classes {
    /// One more order of class `vtable` (C's join_pord_classes): a fifth class is not counted.
    fn add(&mut self, vtable: u32) {
        let mut k = 0;
        while k < CLASSES && self.vtables[k] != 0 && self.vtables[k] != vtable {
            k += 1;
        }
        if k < CLASSES {
            if self.vtables[k] == 0 {
                self.vtables[k] = vtable;
            }
            self.counts[k] = self.counts[k].wrapping_add(1);
        }
    }
}

/// A lock entry X4 imports (EnterCriticalSection / LeaveCriticalSection: the dispatch brackets its swap with them).
type LockFn = extern "C" fn(Address);

/// An order's deleting destructor (slot delete: (order, 1) frees it).
type DeleteFn = extern "C" fn(Address, c_int);

/// C's join_pord_walk: the queued orders counted by class into `classes`; with `drop` the list emptied under its
/// lock and every order destroyed. The count; -1: manager, list or (drop) lock imports unreadable.
pub fn walk_orders(drop: bool, classes: &mut Classes) -> i64 {
    *classes = Classes::default();
    let read = reader();
    let Some(manager) = read.read::<Address>(image::address(pathing_manager::global::INSTANCE.rva)) else {
        return -1;
    };
    if manager.is_null() {
        return -1;
    }
    let list = manager.offset(pathing_manager::ORDERS);
    let Some(sentinel) = read.read::<Address>(list).filter(|s| !s.is_null()) else { return -1 };
    match read.read::<u64>(list.offset(std_list::proposed::SIZE)) {
        Some(size) if size <= ORDERS_MAX => {}
        _ => return -1,
    }
    let lock_at = manager.offset(pathing_manager::ORDER_LOCK);
    let (lock, unlock) = if drop {
        let lock = read.read::<Address>(image::address(x4_image::global::IMPORT_ENTER_CRITICAL_SECTION.rva));
        let Some(lock) = lock else { return -1 };
        let unlock = read.read::<Address>(image::address(pathing_manager::global::ORDER_UNLOCK_IMPORT.rva));
        let Some(unlock) = unlock else { return -1 };
        match (lock.as_c_fn::<LockFn>(), unlock.as_c_fn::<LockFn>()) {
            (Some(lock), Some(unlock)) => (Some(lock), Some(unlock)),
            _ => return -1,
        }
    } else {
        (None, None)
    };
    if let Some(lock) = lock {
        lock(lock_at);
    }
    let Some(first) = read.read::<Address>(sentinel) else {
        if let Some(unlock) = unlock {
            unlock(lock_at);
        }
        return -1;
    };
    if drop && first != sentinel {
        // the list empty: the sentinel linked to itself, size 0
        sentinel.store_plain::<Address>(sentinel);
        sentinel.offset(std_list_node::PREV).store_plain::<Address>(sentinel);
        list.offset(std_list::proposed::SIZE).store_plain::<u64>(0);
    }
    if let Some(unlock) = unlock {
        unlock(lock_at);
    }
    walk_list(first, sentinel, drop, classes)
}

/// The detached (or live, when counting only) nodes from `first` to the sentinel: each order counted by class,
/// destroyed with `drop`. The nodes walked (at most ORDERS_MAX; a node that cannot be read ends the walk).
fn walk_list(first: Address, sentinel: Address, drop: bool, classes: &mut Classes) -> i64 {
    let read = reader();
    let image_base = Address::new(image::base() as usize);
    let mut count: i64 = 0;
    let mut node = first;
    while !node.is_null() && node != sentinel && (count as u64) < ORDERS_MAX {
        let Some(next) = read.read::<Address>(node) else { break };
        let Some(order) = read.read::<Address>(node.offset(pathing_order_node::proposed::ORDER)) else {
            break;
        };
        if !order.is_null()
            && let Some(vtable) = read.read::<Address>(order)
            && vtable.value() > image_base.value()
        {
            classes.add(image::rva900_of(vtable) as u32);
        }
        if drop && !order.is_null() {
            order_delete(order);
            STATE.dropped.set(STATE.dropped.get().wrapping_add(1));
        }
        node = next;
        count += 1;
    }
    count
}

/// An order destroyed by its vtable's deleting destructor with 1 (C reads the vtable and the slot unguarded).
fn order_delete(order: Address) {
    let vtable = order.load_plain::<Address>();
    let entry = vtable.offset(path_order::proposed::slot::DELETE.offset()).load_plain::<Address>();
    let delete = entry.as_c_fn::<DeleteFn>().expect("an order's deleting destructor"); // C calls it unchecked
    delete(order, 1);
}
