//! A rule manager's counter and size, and how many of its rules each slot's faction owns (the receipt).
use x4::Address;
use x4::data;

use super::c_api::PLAYER_SLOTS;
use super::rules_find::{manager, pointer_at};
use super::types::{DEPTH_MAX, TREE_MAX};

/// Slots of the receipt.
const SLOTS: usize = PLAYER_SLOTS as usize;

/// What one manager's walk found (uifac_walk's out values).
pub struct Walk {
    /// Rules each slot's faction owns.
    pub counts: [u32; SLOTS],
    /// The manager's ID counter.
    pub counter: i32,
    /// The manager's rule count.
    pub size: u64,
}

/// Walks a kind's rules in order as X4's lister does; None when any step cannot be read (uifac_walk).
/// `walk` holds what was read up to the failure, as C's out values do.
pub fn count(kind: u32, factions: &[Address; SLOTS], walk: &mut Walk) -> bool {
    walk.counts = [0; SLOTS];
    walk.counter = 0;
    walk.size = 0;
    let Some(m) = manager(kind) else { return false };
    let Some(counter) = m.offset(data::rule_manager::proposed::ID_COUNTER.offset).read::<i32>() else {
        return false;
    };
    walk.counter = counter;
    let Some(size) = m.offset(data::rule_manager::proposed::RULE_COUNT.offset).read::<u64>() else {
        return false;
    };
    walk.size = size;
    let Some(mut node) = pointer_at(m.offset(data::rule_manager::proposed::TREE_LEFTMOST.offset)) else {
        return false;
    };
    let header = m.offset(data::rule_manager::proposed::TREE_HEADER);
    let mut steps = 0u32;
    while !node.is_null() && node != header {
        if steps > TREE_MAX || u64::from(steps) > walk.size {
            return false;
        }
        let Some(value) = pointer_at(node.offset(data::x4_tree_node::VALUE)) else { return false };
        let mut owner = Address::NULL;
        if !value.is_null() {
            let Some(read) = pointer_at(value.offset(data::rule::proposed::OWNER.offset)) else {
                return false;
            };
            owner = read;
        }
        for (s, faction) in factions.iter().enumerate() {
            if !faction.is_null() && owner == *faction {
                walk.counts[s] += 1;
            }
        }
        let Some(next) = pointer_at(node.offset(data::x4_tree_node::RIGHT)) else { return false };
        if !next.is_null() {
            node = next;
            let mut d = 0u32;
            loop {
                if d > DEPTH_MAX {
                    return false;
                }
                let Some(left) = pointer_at(node.offset(data::x4_tree_node::LEFT)) else { return false };
                if left.is_null() {
                    break;
                }
                node = left;
                d += 1;
            }
        } else {
            let mut child = node;
            let mut parent;
            let mut d = 0u32;
            loop {
                if d > DEPTH_MAX {
                    return false;
                }
                let Some(up) = pointer_at(child.offset(data::x4_tree_node::PARENT)) else { return false };
                parent = up;
                if parent.is_null() {
                    return false;
                }
                let Some(left) = pointer_at(parent.offset(data::x4_tree_node::LEFT)) else { return false };
                if left == child {
                    break;
                }
                child = parent;
                d += 1;
            }
            node = parent;
        }
        steps += 1;
    }
    true
}
