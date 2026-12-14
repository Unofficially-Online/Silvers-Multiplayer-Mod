//! A database map of X4 (an ID hash -> object tree) walked in key order through guarded reads (C's ao_walk): another
//! thread may be creating macros meanwhile. Also determinism/creation/macro_arena.h's walk.
use x4::Address;
use x4::data::{x4_map, x4_tree_node};

use super::types::Entry;

/// Steps up or down the tree from one node at most.
const STEP_LIMIT: u32 = 4096;
/// Bytes of a node read at once: up to its value.
const NODE_BYTES: usize = x4_tree_node::VALUE + 8;

/// The 8-byte word at `at` of a node's bytes.
fn word(node: &[u8; NODE_BYTES], at: usize) -> u64 {
    let mut bytes = [0u8; 8];
    bytes.copy_from_slice(&node[at..at + 8]);
    u64::from_le_bytes(bytes)
}

/// The leftmost node under `right` (a node's successor below it); None when a read fails or the limit is passed.
fn find_leftmost(right: u64) -> Option<Address> {
    let mut r = Address::new(right as usize);
    let mut guard = 0u32;
    loop {
        guard += 1;
        if guard > STEP_LIMIT {
            return None;
        }
        let left = r.offset(x4_tree_node::LEFT).read::<u64>()?;
        if left == 0 {
            return Some(r);
        }
        r = Address::new(left as usize);
    }
}

/// The first ancestor of `node` reached from its left child (a node's successor above it); None when a read fails or
/// the limit is passed.
fn find_ancestor(node: Address) -> Option<Address> {
    let mut child = node;
    let mut guard = 0u32;
    loop {
        guard += 1;
        if guard > STEP_LIMIT {
            return None;
        }
        let parent = child.offset(x4_tree_node::PARENT).read::<u64>()?;
        let left = Address::new(parent as usize).offset(x4_tree_node::LEFT).read::<u64>()?;
        if left == child.value() as u64 {
            return Some(Address::new(parent as usize));
        }
        child = Address::new(parent as usize);
    }
}

/// The map's nodes in key order into `entries` (address = the node's value, id = its key's low 32 bits): how many,
/// and whether the walk broke off (a failed read, `entries` full, a step limit passed).
pub fn read_map(map: Address, entries: &mut [Entry]) -> (usize, bool) {
    let Some(first) = map.offset(x4_map::FIRST).read::<u64>() else {
        return (0, true);
    };
    let mut k = 0;
    let mut n = Address::new(first as usize);
    while !n.is_null() && n.value() != map.value() {
        let mut node = [0u8; NODE_BYTES];
        if k >= entries.len() || !n.read_into(&mut node) {
            return (k, true);
        }
        let id = word(&node, x4_tree_node::KEY);
        let object = word(&node, x4_tree_node::VALUE);
        let right = word(&node, x4_tree_node::RIGHT);
        entries[k].address = object;
        entries[k].id = id as u32;
        k += 1;
        let next = if right != 0 { find_leftmost(right) } else { find_ancestor(n) };
        let Some(next) = next else {
            return (k, true);
        };
        n = next;
    }
    (k, false)
}
