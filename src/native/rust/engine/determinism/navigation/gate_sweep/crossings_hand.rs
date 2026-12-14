//! The gate tick (frame thread, before the frame): each crossing X4 did not take is handed to X4's trigger, in the
//! order of gate and ship ID, GSW_DELAY ticks after it was noted.
use x4::data::component;
use x4::{Address, Ordering};

use super::c_api;
use super::lock_take::locked;
use super::state::STATE;
use super::types::{DELAY, GAP, SECTOR_DEPTH};

/// What the hand-over takes from a due record (copied under the lock).
#[derive(Clone, Copy)]
struct Due {
    /// The gate as noted.
    gate: Address,
    /// The ship as noted.
    ship: Address,
    /// The gate's runtime ID.
    gate_id: u64,
    /// The ship's runtime ID.
    ship_id: u64,
    /// X4's own trigger took it.
    taken: bool,
    /// Noted longer ago than the delay and a gap.
    stale: bool,
}

/// The sector ancestor of `component` (class sector), NULL when none within SECTOR_DEPTH or a parent is unreadable.
fn sector_of(component: Address) -> Address {
    let mut a = component;
    for _ in 0..SECTOR_DEPTH {
        if a.is_null() {
            return Address::new(0);
        }
        if c_api::is_class(a, component::CLASS_SECTOR) {
            return a;
        }
        match a.offset(component::PARENT.offset).read::<usize>() {
            Some(parent) => a = Address::new(parent),
            None => return Address::new(0),
        }
    }
    Address::new(0)
}

/// The due record first by gate and ship ID, taken off the pending list; None when nothing is due.
fn next_due(tick: u64) -> Option<Due> {
    locked(|| {
        STATE.entries.with_mut(|entries| {
            let mut next: Option<usize> = None;
            for (i, e) in entries.iter().enumerate() {
                if e.used == 0 || e.pending == 0 || tick < e.noted.wrapping_add(DELAY) {
                    continue;
                }
                let first = next.is_none_or(|n| {
                    let o = &entries[n];
                    e.gate_id < o.gate_id || (e.gate_id == o.gate_id && e.ship_id < o.ship_id)
                });
                if first {
                    next = Some(i);
                }
            }
            let e = &mut entries[next?];
            let due = Due {
                gate: e.gate,
                ship: e.ship,
                gate_id: e.gate_id,
                ship_id: e.ship_id,
                taken: e.taken != 0,
                stale: tick > e.noted.wrapping_add(DELAY).wrapping_add(GAP),
            };
            e.pending = 0;
            e.taken = 0;
            Some(due)
        })
    })
}

/// Whether the noted ship and gate are still those objects, in one sector.
fn still_there(due: &Due) -> bool {
    due.ship.offset(component::RUNTIME_ID.offset).read::<u64>() == Some(due.ship_id)
        && due.gate.offset(component::RUNTIME_ID.offset).read::<u64>() == Some(due.gate_id)
        && sector_of(due.ship) == sector_of(due.gate)
}

/// The gate tick's hand-over (C's gsw_tick).
pub fn hand_over() {
    if STATE.installed.get() == 0 {
        return;
    }
    let tick = c_api::tick();
    while let Some(due) = next_due(tick) {
        if due.taken {
            continue;
        }
        if due.stale || !still_there(&due) {
            STATE.left.fetch_add(1, Ordering::SeqCst);
            continue;
        }
        STATE.fired.fetch_add(1, Ordering::SeqCst);
        c_api::trigger_native(due.gate, due.ship);
    }
}
