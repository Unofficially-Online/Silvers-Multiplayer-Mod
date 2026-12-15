//! A lift button and its platform can live in different lists. Only the universe player's
//! listener ends the animation. Settle guest entries with no remaining work on the same tick.
use x4::Address;
use x4::c::c_int;
use x4::guard::{self, Filter};

use super::c_api;
use super::parts_apply::{entry_rest, rest};
use super::state::{STATE, bump};

pub use super::x4_needs::{GROUP, LISTS, LOCKED, MEMORY, STRIDE};

/// Independent caps on nodes, component rows and entries.
pub const BOUND: usize = 4096;

/// A connection without a group matches only itself.
pub fn member(record: Address, other: Address, none: i32) -> bool {
    if record == other {
        return true;
    }
    if record.is_null() || other.is_null() {
        return false;
    }
    record
        .offset(GROUP)
        .read::<i32>()
        .is_some_and(|id| id != none && other.offset(GROUP).read::<i32>() == Some(id))
}

/// Only a moving part without a pending request, animation or lock can reach its destination here.
fn destination(state: i32, queued: i32, count: i32, lock: u8) -> Option<i32> {
    (matches!(state, 1 | 3) && queued == 0 && count == 0 && lock == 0).then(|| rest(state))
}

/// Take one consistent header sample before writing the new state and resetting the times.
fn settle(entry: Address) -> u32 {
    let Some(head) = entry.read::<[i32; 8]>() else {
        return 0;
    };
    let Some(state) = destination(head[4], head[5], head[6], head[7].to_ne_bytes()[0]) else {
        return 0;
    };
    entry_rest(entry, state);
    1
}

/// Walk both vectors in engine order. A row or node that disappears cuts the walk.
fn walk(player: Address, component: Address, mut visit: impl FnMut(usize, Address)) -> bool {
    let Some(head) = player.offset(MEMORY).read::<Address>().filter(|p| !p.is_null()) else {
        return true;
    };
    let Some(mut node) = head.read::<Address>() else {
        return true;
    };
    let (mut nodes, mut rows, mut entries) = (0, 0, 0);
    while !node.is_null() && node != head {
        nodes += 1;
        if nodes > BOUND {
            return false;
        }
        for list in 0..2 {
            let vector = node.offset(LISTS + 8 * list).read::<Address>().filter(|p| !p.is_null());
            let Some([mut item, end]) = vector.and_then(|v| v.read::<[Address; 2]>()) else {
                continue;
            };
            while !item.is_null() && item < end {
                rows += 1;
                if rows > BOUND {
                    return false;
                }
                let Some([object, mut entry, limit]) = item.read::<[Address; 3]>() else {
                    return false;
                };
                item = item.offset(32);
                if object.is_null() || (!component.is_null() && object != component) {
                    continue;
                }
                while !entry.is_null() && entry < limit {
                    entries += 1;
                    if entries > BOUND {
                        return false;
                    }
                    visit(list, entry);
                    entry = entry.offset(STRIDE);
                }
            }
        }
        let Some(next) = node.read::<Address>() else {
            return false;
        };
        node = next;
    }
    true
}

/// A press can start several grouped animations. Settle every distinct guest once.
pub fn after_press(component: Address, record: Address) -> u32 {
    let mut none = 0;
    if component.is_null() || record.is_null() || c_api::group_none(&mut none) == 0 {
        return 0;
    }
    let p1 = c_api::part_player(1);
    let mut rested = 0;
    let result = guard::catch(Filter::AccessViolation, || {
        let mut seen = [Address::NULL; c_api::SLOTS as usize];
        for k in 2..=c_api::SLOTS {
            let player = c_api::part_player(k);
            if player.is_null() || player == p1 || seen.contains(&player) {
                continue;
            }
            seen[k as usize - 1] = player;
            if !walk(player, component, |_, entry| {
                if entry.read::<Address>().is_some_and(|rec| member(record, rec, none)) {
                    rested += settle(entry);
                }
            }) {
                c_api::group_cut();
            }
        }
    });
    if result.is_err() {
        bump(&STATE.counts.faults);
    }
    c_api::group_call();
    c_api::group_add(rested);
    rested
}

/// An entry's connection record's flags (C's UICS_RECORD_FLAGS).
const RECORD_FLAGS: usize = 0xf0;
/// trigger_nearby in a record's flags (C's UICS_RECORD_NEARBY).
const RECORD_NEARBY: u64 = 1 << 34;

/// X4LS_DOOR_REST: a guest's nearby door that nothing counts, queues or locks finishes the direction it took
/// (C's uics_door_rest); no animation asked, no lock changed.
fn door_rest(entry: Address) {
    let Some(head) = entry.read::<[i32; 8]>() else { return };
    let state = head[4];
    let nearby = entry
        .read::<Address>()
        .filter(|record| !record.is_null())
        .and_then(|record| record.offset(RECORD_FLAGS).read::<u64>())
        .is_some_and(|flags| flags & RECORD_NEARBY != 0);
    if !matches!(state, 1 | 3) || !nearby {
        return;
    }
    if settle(entry) == 0 {
        c_api::door_held();
        return;
    }
    c_api::door_rested(c_int::from(state == 1));
}

/// Leave the second list's boxed entries to the doors pass (X4LS_DOOR_REST: a nearby door's at rest first).
pub fn update(player: Address) -> u32 {
    if player.is_null()
        || c_api::group_update_on() == 0
        || c_api::parts_on() == 0
        || player == c_api::part_player(1)
    {
        return 0;
    }
    let mut rested = 0;
    let result = guard::catch(Filter::AccessViolation, || {
        if !walk(player, Address::NULL, |list, entry| {
            let boxed =
                if list == 0 { Some(false) } else { entry.offset(8).read::<Address>().map(|b| !b.is_null()) };
            match boxed {
                Some(false) => rested += settle(entry),
                Some(true) if c_api::door_rest_on() != 0 => door_rest(entry),
                _ => {}
            }
        }) {
            c_api::group_cut();
        }
    });
    if result.is_err() {
        bump(&STATE.counts.faults);
    }
    if rested != 0 {
        c_api::update_add(rested);
    }
    rested
}

#[cfg(test)]
/// Lift button and platform can finish in opposite directions.
mod tests {
    use super::destination;

    /// Only entries whose engine listener will never fire advance here.
    #[test]
    fn guest_lift_finishes_once() {
        for (moving, idle) in [(1, 2), (3, 4)] {
            assert_eq!(destination(moving, 0, 0, 0), Some(idle));
            assert_eq!(destination(idle, 0, 0, 0), None);
            assert_eq!(destination(moving, 1, 0, 0), None);
            assert_eq!(destination(moving, 0, 1, 0), None);
            assert_eq!(destination(moving, 0, 0, 1), None);
        }
    }
}
