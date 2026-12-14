//! The range finds (find_cluster_in_range, find_sector_in_range): their range tree walked in order, measured and,
//! in mode sort, its (Component*, jumps) pairs rewritten along the walk in canonical order before X4's store
//! walks it. UI thread (the kept C hook calls in, then tail-jumps to the store).
use x4::c::Reader;
use x4::data::{find_space_in_range_action, range_tree, range_tree_node};
use x4::guard::{self, Filter};
use x4::{Address, image};

use super::c_api::Lookup;
use super::calls_filter::filter_call;
use super::calls_log::log_call;
use super::order_compute::measure;
use super::state::{STATE, count, fail};
use super::types::{CALL_BYTES, NODE_LEFT, NODE_RIGHT, SPACE_DEPTH, SPACE_MAX, mode, site};

/// A node or link address is 8-aligned.
fn misaligned(address: usize) -> bool {
    address & 7 != 0
}

/// The leftmost node of the subtree under `right`; 0 on an unreadable or misaligned link or a walk too long.
fn find_leftmost(mut right: usize, reader: Reader) -> usize {
    for _ in 0..SPACE_DEPTH {
        if misaligned(right) {
            return 0;
        }
        let Some(link) = reader.read::<usize>(Address::new(right).offset(NODE_LEFT)) else {
            return 0;
        };
        if link == 0 {
            return right;
        }
        right = link;
    }
    0
}

/// The first ancestor of `node` reached from its left subtree; 0 on an unreadable or misaligned link or a walk
/// too long.
fn find_ancestor(node: usize, reader: Reader) -> usize {
    let mut child = node;
    for _ in 0..SPACE_DEPTH {
        let Some(parent) = reader.read::<usize>(Address::new(child)) else {
            return 0;
        };
        if parent == 0 || misaligned(parent) {
            return 0;
        }
        let Some(link) = reader.read::<usize>(Address::new(parent).offset(NODE_LEFT)) else {
            return 0;
        };
        if link == child {
            return parent;
        }
        child = parent;
    }
    0
}

/// In-order successor in the range tree (C's find_order_space_next): the right subtree's leftmost node, else the
/// first ancestor reached from its left subtree; the tree object ends the walk; 0 on a bad link or a long walk.
pub fn find_next(node: usize, reader: Reader) -> usize {
    let Some(right) = reader.read::<usize>(Address::new(node).offset(NODE_RIGHT)) else {
        return 0;
    };
    if right != 0 { find_leftmost(right, reader) } else { find_ancestor(node, reader) }
}

/// The tree's nodes, keys and jumps into the work buffers along the walk; false when a node is unreadable or the
/// walk does not end at the tree object after `raw` nodes.
fn read_tree(tree: usize, first: usize, raw: u32, reader: Reader) -> bool {
    let mut node = first;
    for i in 0..raw as usize {
        if node == 0 || node == tree || misaligned(node) {
            return false;
        }
        let Some(key) = reader.read::<usize>(Address::new(node).offset(range_tree_node::COMPONENT)) else {
            return false;
        };
        let Some(jumps) = reader.read::<i32>(Address::new(node).offset(range_tree_node::JUMPS)) else {
            return false;
        };
        STATE.work.space_nodes.set_at(i, node);
        STATE.work.raw.set_at(i, key);
        STATE.work.space_jumps.set_at(i, jumps);
        node = find_next(node, reader);
    }
    node == tree
}

/// The (Component*, jumps) pairs rewritten along the walk in canonical order; false when a write faulted (C's
/// __try block).
fn write_tree(kept: u32) -> bool {
    guard::catch(Filter::Any, || {
        for i in 0..kept as usize {
            let node = Address::new(STATE.work.space_nodes.at(i));
            let entry = STATE.work.entries.at(i);
            let jumps = STATE.work.space_jumps.at(entry.index as usize);
            node.offset(range_tree_node::COMPONENT).store_plain::<usize>(entry.pointer);
            node.offset(range_tree_node::JUMPS).store_plain::<i32>(jumps);
        }
    })
    .is_ok()
}

/// Canonicalizes (sort) or measures (observe) one range find's tree before its store walks it (C's
/// find_order_space_process); a walk not ending at the tree after count nodes, a bad node or a repeat fails.
pub fn apply_tree(back: usize, tree: Address, reader: Reader, lookup: Lookup) {
    count(&STATE.counters.calls);
    count(&STATE.counters.space_calls);
    let expected = image::address(find_space_in_range_action::site::STORE_CALL.rva).offset(CALL_BYTES);
    if !filter_call(back, expected) {
        return;
    }
    let t = tree.value();
    let mut first = 0usize;
    let mut raw = 0u64;
    let readable = t != 0
        && !misaligned(t)
        && reader.read::<usize>(tree.offset(range_tree::FIRST)).map(|v| first = v).is_some()
        && reader.read::<u64>(tree.offset(range_tree::COUNT)).map(|v| raw = v).is_some();
    if !readable {
        fail(&STATE.counters.unreadable);
        return;
    }
    if raw > SPACE_MAX as u64 {
        fail(&STATE.counters.oversize);
        return;
    }
    if !read_tree(t, first, raw as u32, reader) {
        fail(&STATE.counters.unreadable);
        return;
    }
    let Some(m) = measure(raw as u32, reader, lookup) else {
        return;
    };
    if m.duplicates != 0 || m.count != raw as u32 {
        fail(&STATE.counters.unreadable);
        return;
    }
    if STATE.install.mode.get() == mode::SORT && m.moved != 0 && !write_tree(m.count) {
        fail(&STATE.counters.unreadable);
        return;
    }
    log_call(raw as u32, &m, site::SPACE);
}
