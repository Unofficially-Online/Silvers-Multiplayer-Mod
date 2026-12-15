//! Keep all dock paths in the same ordered group, after the formation unions.
use x4::Address;

use super::c_api;
use super::map_find::{find, union};

/// An active behaviour wins over a waypoint request. Only steering models can start one.
fn classify(active: bool, asked: impl FnOnce() -> bool) -> u8 {
    if active {
        1
    } else if asked() {
        2
    } else {
        0
    }
}

/// Classify one task in the key stage. A pending waypoint can claim a slot in this very pass.
pub fn key(i: u32, agent: Address) {
    if c_api::dock_mode() == 0 {
        c_api::dock_set(i, 0);
        c_api::dock_steer(i, 0);
        return;
    }
    let model = c_api::dock_model(agent);
    c_api::dock_steer(i, u8::from(!model.is_null()));
    let value = if model.is_null() {
        0
    } else {
        classify(c_api::dock_active(model) != 0, || c_api::dock_asked(agent) != 0)
    };
    c_api::dock_set(i, value);
}

/// Merge into the first flagged task in visit order. Observe mode counts the same risks without a union.
fn group(
    t: u32,
    enabled: bool,
    mut flagged: impl FnMut(u32) -> bool,
    root: impl Fn(u32) -> u32,
    mut join: impl FnMut(u32, u32),
) -> (u32, u32, u32) {
    let mut first = None;
    let (mut count, mut risk, mut merged) = (0, 0, 0);
    for i in 0..t {
        if !flagged(i) {
            continue;
        }
        count += 1;
        let Some(head) = first else {
            first = Some(i);
            continue;
        };
        if root(i) != root(head) {
            risk += 1;
            if enabled {
                join(head, i);
                merged += 1;
            }
        }
    }
    (count, risk, merged)
}

/// The pathing thread owns the union table and the pass counters at this point.
pub fn merge(t: u32) {
    let mode = c_api::dock_mode();
    if mode == 0 {
        return;
    }
    let flagged = |i| {
        if c_api::dock_flag(i) == 0 {
            return false;
        }
        c_api::dock_begin(i);
        true
    };
    let (count, risk, merged) = group(t, mode == 1, flagged, find, union);
    c_api::dock_counts(count, risk, merged);
}

#[cfg(test)]
mod tests {
    use super::group;

    /// An active dock behaviour is sufficient even without any pending waypoints.
    #[test]
    fn active_skips_the_waypoint_scan() {
        assert_eq!(super::classify(true, || panic!()), 1);
        assert_eq!(super::classify(false, || true), 2);
        assert_eq!(super::classify(false, || false), 0);
    }

    /// Only flagged tasks from different groups need a merge.
    #[test]
    fn joins_only_distinct_roots_of_flagged_tasks() {
        let flags = [0, 2, 0, 1, 2];
        let flagged = |i: u32| flags[i as usize] != 0;
        let root = |i| if i == 3 { 1 } else { i };
        let mut joined = None;
        let counts = group(5, true, flagged, root, |a, b| joined = Some((a, b)));
        assert_eq!(counts, (3, 1, 1));
        assert_eq!(joined, Some((1, 4)));
        assert_eq!(group(5, false, flagged, root, |_, _| panic!()), (3, 1, 0));
    }
}
