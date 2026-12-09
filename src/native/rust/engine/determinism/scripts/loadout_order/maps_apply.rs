//! A generator's result map or the existing-users map relinked as a chain in macro ID order before X4 walks it.
//! The maps are local to X4's evaluation, never searched again and freed by their node chunks.
use x4::Address;
use x4::data::{x4_map, x4_tree_node};

use super::calls_apply::fail;
use super::maps_read::read_nodes;
use super::names_read::read_macro_name;
use super::order_compute::compute_order;
use super::state::STATE;
use super::types::{NAME, NODES};

/// The nodes relinked as a right-leaning chain in `index` order: each node's parent the one before (the header for
/// the first), no left child, its right child the next; the header's root and first node the first.
fn apply_chain(map: Address, nodes: &[Address; NODES], index: &[u8; NODES], count: usize) {
    for i in 0..count {
        let n = nodes[index[i] as usize];
        let parent = if i > 0 { nodes[index[i - 1] as usize] } else { map };
        n.offset(x4_tree_node::PARENT).store_plain(parent);
        n.offset(x4_tree_node::LEFT).store_plain(Address::NULL);
        let right = if i + 1 < count { nodes[index[i + 1] as usize] } else { Address::NULL };
        n.offset(x4_tree_node::RIGHT).store_plain(right);
    }
    let first = if count > 0 { nodes[index[0] as usize] } else { Address::NULL };
    map.offset(x4_map::proposed::ROOT).store_plain(first);
    map.offset(x4_map::FIRST).store_plain(if count > 0 { first } else { map });
}

/// The map as a chain in macro ID order; with `second_key` the node's value (an optional second macro) breaks a
/// tie ("first/second"). A map that cannot be put in order is a failure ("nodes", "name").
pub fn apply_canonical_map(map: Address, second_key: bool) {
    let mut nodes = [Address::NULL; NODES];
    let mut index = [0u8; NODES];
    let mut names = [[0u8; NAME]; NODES];
    let Some(count) = read_nodes(map, &mut nodes) else {
        fail(c"nodes");
        return;
    };
    if count < 2 {
        return;
    }
    for i in 0..count {
        let key = nodes[i].offset(x4_tree_node::KEY).load_plain::<Address>();
        let n = read_macro_name(key, &mut names[i]);
        if n != 0 && second_key && n + 2 < NAME {
            names[i][n] = b'/';
            let second = nodes[i].offset(x4_tree_node::VALUE).load_plain::<Address>();
            read_macro_name(second, &mut names[i][n + 1..]);
        }
    }
    if !compute_order(&names, count, &mut index) {
        fail(c"name");
        return;
    }
    apply_chain(map, &nodes, &index, count);
    STATE.relinked.bump();
}
