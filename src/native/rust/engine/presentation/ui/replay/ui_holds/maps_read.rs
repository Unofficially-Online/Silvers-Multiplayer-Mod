//! The UI's counted map of components as it is at the arming: every component it holds, with its count, noted
//! as a native hold. A bounded in-order walk of the std::map's nodes.
use x4::{Address, data};

use super::holds_count::count_taken;
use super::state::STATE;
use super::types::{MAP_DEPTH, MAP_MAX};

/// The subtree at `node` (`head` is the map's header, where the walk ends), in order (uih_read_map).
pub fn read_map(node: Address, head: Address, depth: u32) {
    if node.is_null() || node == head || depth > MAP_DEPTH || STATE.native_count.get() >= MAP_MAX {
        return;
    }
    let Some(left) = node.offset(data::x4_tree_node::LEFT).read::<Address>() else {
        return;
    };
    let Some(right) = node.offset(data::x4_tree_node::RIGHT).read::<Address>() else {
        return;
    };
    let Some(component) = node.offset(data::x4_tree_node::KEY).read::<Address>() else {
        return;
    };
    let Some(count) = node.offset(data::x4_tree_node::VALUE).read::<i32>() else {
        return;
    };
    read_map(left, head, depth + 1);
    if !component.is_null() && count > 0 {
        count_taken(component.component(), count as u32);
        STATE.native_count.set(STATE.native_count.get().wrapping_add(1));
    }
    read_map(right, head, depth + 1);
}
