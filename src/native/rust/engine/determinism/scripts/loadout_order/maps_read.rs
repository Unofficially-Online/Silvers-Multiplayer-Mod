//! Walks of X4's own maps (an ordered tree whose header is the end node): the in-order successor, the nodes in
//! map order, and a station's stock of a macro. Plain reads, where C reads plainly.
use x4::Address;
use x4::data::{defensible, x4_map, x4_tree_node};

use super::types::NODES;

/// The node after `node` in map order (the header when `node` is the last); also pick_order.h's walk.
pub fn find_next(node: Address) -> Address {
    let mut right = node.offset(x4_tree_node::RIGHT).load_plain::<Address>();
    if !right.is_null() {
        loop {
            let left = right.offset(x4_tree_node::LEFT).load_plain::<Address>();
            if left.is_null() {
                return right;
            }
            right = left;
        }
    }
    let mut node = node;
    let mut parent = node.offset(x4_tree_node::PARENT).load_plain::<Address>();
    while parent.offset(x4_tree_node::LEFT).load_plain::<Address>() != node {
        node = parent;
        parent = parent.offset(x4_tree_node::PARENT).load_plain::<Address>();
    }
    parent
}

/// The map's nodes in map order into `nodes`; their count, None when they do not fit or the walk does not match
/// the map's size (C's 0xffffffff).
pub fn read_nodes(map: Address, nodes: &mut [Address]) -> Option<usize> {
    let size = map.offset(x4_map::SIZE).load_plain::<u64>();
    if size > NODES as u64 {
        return None;
    }
    let mut k = 0;
    let mut n = map.offset(x4_map::FIRST).load_plain::<Address>();
    while n != map {
        if k >= NODES {
            return None;
        }
        nodes[k] = n;
        k += 1;
        n = find_next(n);
    }
    if k as u64 == size { Some(k) } else { None }
}

/// The station's stock of a macro: its ammunition storage map searched by the macro's address, the node's value;
/// 0 when the macro is not there.
pub fn read_stock(container: Address, macro_object: Address) -> i32 {
    let map = container.offset(defensible::AMMUNITION_STORAGE);
    let mut best = map;
    let mut n = map.offset(x4_map::proposed::ROOT).load_plain::<Address>();
    while !n.is_null() {
        if n.offset(x4_tree_node::KEY).load_plain::<usize>() < macro_object.value() {
            n = n.offset(x4_tree_node::RIGHT).load_plain::<Address>();
        } else {
            best = n;
            n = n.offset(x4_tree_node::LEFT).load_plain::<Address>();
        }
    }
    if best != map && best.offset(x4_tree_node::KEY).load_plain::<usize>() == macro_object.value() {
        best.offset(x4_tree_node::VALUE).load_plain::<i32>()
    } else {
        0
    }
}
