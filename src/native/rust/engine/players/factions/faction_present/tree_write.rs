//! The faction tree exchange: two nodes change places and keys, their factions hash and id. The tree's order holds
//! (each key sits where it sat); the same call again undoes it. C's plain loads and stores, in C's order.
use x4::Address;
use x4::data::{faction, faction_tree_node as node};

use super::tree_read::link;

/// The words of a node's links and colour, traded first (FPRES_N_KEY bytes).
const LINK_WORDS: usize = node::proposed::KEY / 8;
/// The words of a faction's id string object (FPRES_F_ID_SIZE bytes).
const ID_WORDS: usize = faction::proposed::ID_SIZE as usize / 8;

/// The address `value` stored at `at` (fpres_put).
pub fn put(at: Address, value: Address) {
    at.store_plain::<u64>(value.value() as u64);
}

/// WORDS words at `a` and `b` exchanged as C's three memcpy through a buffer (fpres_trade).
fn trade<const WORDS: usize>(a: Address, b: Address) {
    let t: [u64; WORDS] = core::array::from_fn(|i| a.offset(8 * i).load_plain::<u64>());
    for i in 0..WORDS {
        a.offset(8 * i).store_plain::<u64>(b.offset(8 * i).load_plain::<u64>());
    }
    for (i, word) in t.iter().enumerate() {
        b.offset(8 * i).store_plain::<u64>(*word);
    }
}

/// Where n's parent names the node that stood in n's place; null when none or when the parent is `other`
/// (fpres_parent_link).
fn parent_link(n: Address, other: Address) -> Address {
    let p = link(n.offset(node::proposed::PARENT));
    if p.is_null() || p == other {
        return Address::NULL;
    }
    if link(p.offset(node::proposed::LEFT)) == other {
        return p.offset(node::proposed::LEFT);
    }
    if link(p.offset(node::proposed::RIGHT)) == other {
        return p.offset(node::proposed::RIGHT);
    }
    Address::NULL
}

/// Two nodes change places in the tree and take each other's key; their factions each other's hash and id
/// (fpres_exchange).
pub fn exchange(anchor: Address, a: Address, b: Address) {
    let links = [node::proposed::PARENT, node::proposed::LEFT, node::proposed::RIGHT];
    let pair = [a, b];
    trade::<LINK_WORDS>(a, b); // parent, left, right, colour
    // a link to itself: the other node was its neighbour and now stands where it stood
    for i in 0..2 {
        for &l in &links {
            if link(pair[i].offset(l)) == pair[i] {
                put(pair[i].offset(l), pair[1 - i]);
            }
        }
    }
    // both found before either is written
    let up = [parent_link(a, b), parent_link(b, a)];
    for i in 0..2 {
        let n = pair[i];
        let left = link(n.offset(node::proposed::LEFT));
        let right = link(n.offset(node::proposed::RIGHT));
        if !up[i].is_null() {
            put(up[i], n);
        }
        if !left.is_null() {
            put(left.offset(node::proposed::PARENT), n);
        }
        if !right.is_null() {
            put(right.offset(node::proposed::PARENT), n);
        }
    }
    let begin = link(anchor.offset(x4::data::faction_table::proposed::TREE_LEFTMOST));
    if begin == a {
        put(anchor.offset(x4::data::faction_table::proposed::TREE_LEFTMOST), b);
    } else if begin == b {
        put(anchor.offset(x4::data::faction_table::proposed::TREE_LEFTMOST), a);
    }
    trade::<1>(a.offset(node::proposed::KEY), b.offset(node::proposed::KEY));
    let (fa, fb) = (a.offset(node::proposed::FACTION), b.offset(node::proposed::FACTION));
    trade::<1>(fa.offset(faction::proposed::ID_HASH), fb.offset(faction::proposed::ID_HASH));
    trade::<ID_WORDS>(fa.offset(faction::proposed::ID), fb.offset(faction::proposed::ID));
}
