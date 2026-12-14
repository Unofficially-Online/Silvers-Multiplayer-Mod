//! One step of an in-order walk of X4's own tree (parent +0, left, right; the root is the header's left).
use x4::Address;
use x4::data::x4_tree_node;

use super::types::TREE_DEPTH;

/// X4's tree node after `node`; None when a link is unreadable or the walk is too deep (C's eev_next: NULL).
pub fn node_next(node: Address) -> Option<Address> {
    let right = node.offset(x4_tree_node::RIGHT).read::<Address>()?;
    if right != Address::NULL {
        let mut next = right;
        for _ in 0..TREE_DEPTH {
            let left = next.offset(x4_tree_node::LEFT).read::<Address>()?;
            if left == Address::NULL {
                return Some(next);
            }
            next = left;
        }
        return None;
    }
    let mut node = node;
    for _ in 0..TREE_DEPTH {
        let next = node.offset(x4_tree_node::PARENT).read::<Address>().filter(|&p| p != Address::NULL)?;
        let left = next.offset(x4_tree_node::LEFT).read::<Address>()?;
        if left == node {
            return Some(next);
        }
        node = next;
    }
    None
}
