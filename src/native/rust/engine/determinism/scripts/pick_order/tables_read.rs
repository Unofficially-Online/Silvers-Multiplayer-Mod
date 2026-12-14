//! A selection table's entries in the two orders: its node pool (insertion = XML file order) and its map (heap order).
use x4::Address;
use x4::data::{node_chunk, selection_table, selection_table_node};

use super::c_api::next_node;
use super::types::{CHUNKS, NODE_BYTES};

/// The entries in node-pool order (C's po_pool): chunks oldest first, each ascending, free nodes (no parent) skipped;
/// None past CHUNKS chunks, when `nodes` is full, or when the count is not the table's size.
pub fn read_pool(map: Address, nodes: &mut [Address]) -> Option<usize> {
    let mut chunks = [Address::NULL; CHUNKS];
    let mut n = 0;
    let mut chunk = map.offset(selection_table::CHUNKS).load_plain::<Address>();
    while !chunk.is_null() {
        if n >= CHUNKS {
            return None;
        }
        chunks[n] = chunk;
        n += 1;
        chunk = chunk.offset(node_chunk::proposed::OLDER).load_plain::<Address>();
    }
    let mut k = 0;
    while n > 0 {
        n -= 1;
        let chunk = chunks[n];
        let mut node = chunk.offset(node_chunk::NODES);
        let count = chunk.offset(node_chunk::proposed::COUNT).load_plain::<u64>();
        for _ in 0..count {
            if node.offset(selection_table_node::proposed::PARENT).load_plain::<u64>() != 0 {
                if k >= nodes.len() {
                    return None;
                }
                nodes[k] = node;
                k += 1;
            }
            node = node.offset(NODE_BYTES);
        }
    }
    let size = map.offset(selection_table::SIZE).load_plain::<u64>();
    if k as u64 == size { Some(k) } else { None }
}

/// The entries in the map's own order (C's po_tree): from its first node by loadout_order.h's successor until the
/// header. None when they do not fit `nodes`.
pub fn read_tree(map: Address, nodes: &mut [Address]) -> Option<usize> {
    let mut k = 0;
    let mut node = map.offset(selection_table::FIRST).load_plain::<Address>();
    while node.value() != map.value() {
        if k >= nodes.len() {
            return None;
        }
        nodes[k] = node;
        k += 1;
        node = next_node(node);
    }
    Some(k)
}
