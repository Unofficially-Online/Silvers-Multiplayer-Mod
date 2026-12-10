//! X4's InputMapping multimap (a red-black tree whose header's left is the root), walked exactly as X4's
//! dispatchers walk it: the first node of a key with the end of its equal range, and the in-order successor.
use x4::Address;

use super::c_api::{node_key, node_left, node_parent, node_right};

/// pnat_first(header, key, &upper): the first node of key and the end of its equal range; None when key is absent
/// (upper then untouched).
pub fn first(header: Address, key: i32) -> Option<(Address, Address)> {
    let mut x = node_left(header);
    let mut up = header;
    while !x.is_null() {
        if key < node_key(x) {
            up = x;
            x = node_left(x);
        } else if key > node_key(x) {
            x = node_right(x);
        } else {
            let mut r = node_right(x);
            while !r.is_null() {
                if key < node_key(r) {
                    up = r;
                    r = node_left(r);
                } else {
                    r = node_right(r);
                }
            }
            let mut low = x;
            let mut l = node_left(x);
            while !l.is_null() {
                if node_key(l) >= key {
                    low = l;
                    l = node_left(l);
                } else {
                    l = node_right(l);
                }
            }
            return Some((low, up));
        }
    }
    None
}

/// pnat_next(n): the in-order successor, as X4's dispatchers take it.
pub fn next(mut n: Address) -> Address {
    let right = node_right(n);
    if !right.is_null() {
        n = right;
        while !node_left(n).is_null() {
            n = node_left(n);
        }
        return n;
    }
    let mut p = node_parent(n);
    while node_left(p) != n {
        n = p;
        p = node_parent(p);
    }
    p
}
