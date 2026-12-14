//! The joiner's boot event passes held (native_gate_join_hold_boot_events): the classes the session had due at T,
//! every due event of a held class swapped in its source's queue for a stand-in nobody listens to and kept, the
//! kept warp events by source; and the walk of X4's due events source by source that the hold and ATTN set share.
use x4::data::{event_queue, event_queue_node, event_schedule, event_source, warp_event};
use x4::{Address, image};

use super::c_api::{self, reader};
use super::records::EVQT_PAYLOAD;
use super::state::STATE;

/// The classes the hold keeps at most (C's JOIN_BOOTEV_CLASSES).
pub const HELD_CLASSES: usize = 16;

/// The sources one walk visits at most (our bound).
const SOURCES_MAX: u64 = 200_000;

/// The events of one source a walk visits at most (our bound).
const EVENTS_MAX: u64 = 4096;

/// How far past T's game time an event still counts as due at T (our bound for the doubles' rounding).
pub const DUE_SLACK: f64 = 1e-9;

/// One due event the walk found: its source, its queue entry, the event, its vtable and its time.
pub struct DueEvent {
    /// The object the event waits in.
    pub source: Address,
    /// The source's queue entry that holds the event.
    pub entry: Address,
    /// The event.
    pub event: Address,
    /// The event's vtable (as read; any value).
    pub vtable: Address,
    /// The event's time.
    pub time: f64,
}

/// What a visit tells the walk.
pub enum Visit {
    /// On to the next due event.
    Next,
    /// The walk ends here.
    Stop,
}

/// How a walk ended.
pub enum Walk {
    /// X4's schedule was empty or unreadable: nothing visited.
    NoSchedule,
    /// Every due event visited.
    Done,
    /// A visit stopped it.
    Stopped,
}

/// How one source's turn ended.
enum Turn {
    /// The schedule's next source is not due: the walk is done.
    Done,
    /// On to the next source.
    Next,
    /// A visit stopped the walk.
    Stopped,
}

/// Every event due at `now` in X4's schedule of sources, in order, each handed to `visit` (sources whose time is past
/// `now` end the walk; a source or event that cannot be read is passed over).
pub fn walk_due(now: f64, mut visit: impl FnMut(&DueEvent) -> Visit) -> Walk {
    let read = reader();
    let count = read.read::<u64>(c_api::schedule_count_at()).unwrap_or(0);
    if count == 0 {
        return Walk::NoSchedule;
    }
    let Some(mut node) = read.read::<Address>(c_api::schedule_leftmost_at()) else {
        return Walk::NoSchedule;
    };
    let mut i: u64 = 0;
    while i < count && i < SOURCES_MAX && !node.is_null() {
        match source_turn(node, now, &mut visit) {
            Turn::Done => return Walk::Done,
            Turn::Stopped => return Walk::Stopped,
            Turn::Next => {}
        }
        i += 1;
        node = c_api::event_next(node);
    }
    Walk::Done
}

/// One schedule node's source: its due events handed to `visit` in its queue's order.
fn source_turn(node: Address, now: f64, visit: &mut impl FnMut(&DueEvent) -> Visit) -> Turn {
    let read = reader();
    let Some(key) = read.read::<f64>(node.offset(event_schedule::proposed::NODE_TIME)) else {
        return Turn::Done;
    };
    if key > now + DUE_SLACK {
        return Turn::Done; // the schedule runs by its sources' next times
    }
    let Some(source) =
        read.read::<Address>(node.offset(event_schedule::proposed::NODE_SOURCE)).filter(|s| !s.is_null())
    else {
        return Turn::Next;
    };
    let Some(queue) = read.read::<Address>(source.offset(event_source::QUEUE)).filter(|q| !q.is_null())
    else {
        return Turn::Next;
    };
    let Some(n) = read.read::<u64>(queue.offset(event_queue::COUNT)) else {
        return Turn::Next;
    };
    let Some(mut entry) = read.read::<Address>(queue.offset(event_queue::FIRST)) else {
        return Turn::Next;
    };
    let mut k: u64 = 0;
    while k < n && k < EVENTS_MAX && !entry.is_null() {
        let Some(time) = read.read::<f64>(entry.offset(event_queue_node::TIME)) else {
            break;
        };
        if time > now + DUE_SLACK {
            break; // a queue runs by its events' times
        }
        if let Some(due) = due_event(source, entry, time)
            && let Visit::Stop = visit(&due)
        {
            return Turn::Stopped;
        }
        k += 1;
        entry = c_api::event_next(entry);
    }
    Turn::Next
}

/// The queue entry's event and its vtable; None when the entry holds none or it cannot be read.
fn due_event(source: Address, entry: Address, time: f64) -> Option<DueEvent> {
    let read = reader();
    let event = read.read::<Address>(entry.offset(event_queue_node::EVENT)).filter(|e| !e.is_null())?;
    let vtable = read.read::<Address>(event)?;
    Some(DueEvent { source, entry, event, vtable, time })
}

/// C's join_bootev_classes: the classes the session had due at T, from its EVQT records at or before T's game time,
/// the classes the load rebuilds apart (at most HELD_CLASSES, in the records' order).
pub fn classes_compute() {
    let now = f64::from_bits(c_api::rx_game_bits());
    let mut classes = STATE.bootev_classes.get();
    let mut count: usize = 0;
    STATE.bootev_class_count.set(0);
    for record in c_api::rx_evqt() {
        let time = f64::from_bits(record.time);
        if record.cls == 0
            || record.flags & EVQT_PAYLOAD != 0
            || time > now + DUE_SLACK
            || c_api::evqt_rebuilt(record.cls)
        {
            continue;
        }
        let known = classes[..count].contains(&record.cls);
        if !known && count < HELD_CLASSES {
            classes[count] = record.cls;
            count += 1;
        }
    }
    STATE.bootev_classes.set(classes);
    STATE.bootev_class_count.set(count as u32);
}

/// C's join_bootev_held_class: whether the hold keeps an event of the class `vtable` (with the hold of all events
/// any of X4's classes, never a stand-in).
pub fn held_class(vtable: Address) -> bool {
    if STATE.bootev_all.get() != 0 {
        return vtable.value() >= image::base() as usize
            && image::rva900_of(vtable) < image::IMAGE_SPAN as usize;
    }
    let count = (STATE.bootev_class_count.get() as usize).min(HELD_CLASSES);
    STATE.bootev_classes.get()[..count].iter().any(|class| vtable == image::address(*class))
}

/// C's join_bootev_stash: every event due at T of a held class swapped in its source's queue for a stand-in and kept
/// (stops when the heap refuses a stand-in or the kept list's growth).
pub fn stash() {
    let now = f64::from_bits(c_api::rx_game_bits());
    if STATE.bootev_class_count.get() == 0 && STATE.bootev_all.get() == 0 {
        return;
    }
    walk_due(now, |due| {
        if !held_class(due.vtable) {
            return Visit::Next;
        }
        let standin = c_api::standin_new();
        if standin.is_null() || !c_api::kept_push(due.source, due.event, due.time) {
            c_api::standin_free(standin);
            return Visit::Stop;
        }
        due.entry.offset(event_queue_node::EVENT).store_plain(standin);
        Visit::Next
    });
}

/// C's join_bootev_warp (WARP): the `place`-th kept warp event of `source` in the order the hold kept them (NULL
/// when there is no such) and how many the source has.
pub fn warp_find(source: Address, place: u32) -> (Address, u32) {
    let read = reader();
    let warp = image::address(warp_event::global::VTABLE.rva);
    let mut seen: u32 = 0;
    let mut hit = Address::NULL;
    let mut i: u32 = 0;
    while i < c_api::kept_count() {
        let item = c_api::kept_item(i);
        i += 1;
        if item.source != source || read.read::<Address>(item.event) != Some(warp) {
            continue;
        }
        if seen == place && hit.is_null() {
            hit = item.event;
        }
        seen = seen.wrapping_add(1);
    }
    (hit, seen)
}
