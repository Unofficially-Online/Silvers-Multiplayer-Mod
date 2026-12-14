//! The next node of X4's tree in order (C's rc_fill_next): parent +0, left +8, right +0x10; the header is the
//! root's parent and its left the root (children NULL-terminated). Plain loads of a tree the caller holds.
use x4::Address;

/// The parent word of a node.
const PARENT: usize = 0;
/// The left child word of a node.
const LEFT: usize = 8;
/// The right child word of a node.
const RIGHT: usize = 0x10;

/// The word at `node + offset` as an address.
fn link(node: Address, offset: usize) -> Address {
    Address::new(node.offset(offset).load_plain::<usize>())
}

/// The node after `n` in order (the header after the last).
pub fn next(n: Address) -> Address {
    let mut right = link(n, RIGHT);
    if !right.is_null() {
        loop {
            let left = link(right, LEFT);
            if left.is_null() {
                return right;
            }
            right = left;
        }
    }
    let mut n = n;
    let mut parent = link(n, PARENT);
    while link(parent, LEFT) != n {
        n = parent;
        parent = link(n, PARENT);
    }
    parent
}
