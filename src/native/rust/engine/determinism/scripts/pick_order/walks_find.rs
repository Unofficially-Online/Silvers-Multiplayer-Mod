//! The weighted walk over entries and an entry's place in the pool.
use x4::Address;
use x4::data::selection_table_node;

/// The weight of an entry; 0 counts as 1.
fn weight_of(node: Address) -> i32 {
    let weight = node.offset(selection_table_node::WEIGHT.offset).load_plain::<i32>();
    if weight != 0 { weight } else { 1 }
}

/// The entry the draw `r` lands on (C's po_walk): weights subtracted in order until below zero; None when it runs
/// out.
pub fn find_walked(nodes: &[Address], mut r: i32) -> Option<Address> {
    for &node in nodes {
        r = r.wrapping_sub(weight_of(node));
        if r < 0 {
            return Some(node);
        }
    }
    None
}

/// The entry the draw lands on walking the map from `first` to its header by `next` (the walk without a held list).
pub fn find_walked_in_map(
    map: Address,
    first: Address,
    mut r: i32,
    next: impl Fn(Address) -> Address,
) -> Option<Address> {
    let mut node = first;
    while node.value() != map.value() {
        r = r.wrapping_sub(weight_of(node));
        if r < 0 {
            return Some(node);
        }
        node = next(node);
    }
    None
}

/// The place of `node` in the pool (C's po_position), -1 when absent.
pub fn find_position(pool: &[Address], node: Address) -> i32 {
    pool.iter().position(|&entry| entry.value() == node.value()).map_or(-1, |i| i as i32)
}
