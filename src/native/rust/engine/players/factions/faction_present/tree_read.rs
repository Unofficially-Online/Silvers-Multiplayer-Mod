//! Reads of X4's faction tree with C's plain loads: links, keys, the lookup's walk, a faction's id and hash.
use x4::Address;
use x4::data::{faction, faction_tree_node as node};

use super::c_api;
use super::types::{SHORT_TEXT, TREE_DEPTH};

/// The FNV offset X4's faction id hash starts from.
const FNV_OFFSET: u64 = 0x811c_9dc5;
/// The FNV prime X4's faction id hash multiplies by.
const FNV_PRIME: u64 = 0x0100_0193;

/// The 8-byte word at `at` (fpres_key: C's plain memcpy).
pub fn word(at: Address) -> u64 {
    at.load_plain::<u64>()
}

/// The address held at `at` (fpres_get).
pub fn link(at: Address) -> Address {
    Address::new(word(at) as usize)
}

/// X4's hash of a faction id: the FNV start in a 64-bit word, times the prime, xor the sign-extended byte
/// (fpres_hash).
pub fn hash(id: &[u8]) -> u64 {
    let mut h = FNV_OFFSET;
    for &c in id {
        h = h.wrapping_mul(FNV_PRIME);
        h ^= i64::from(c as i8) as u64;
    }
    h
}

/// The node the tree finds under a key, as the inlined lookup walks; null when there is none (fpres_find).
pub fn find(anchor: Address, key: u64) -> Address {
    let mut n = link(anchor.offset(node::proposed::LEFT));
    let mut depth = 0;
    while !n.is_null() && depth < TREE_DEPTH {
        let k = word(n.offset(node::proposed::KEY));
        if k == key {
            return n;
        }
        n = link(n.offset(if k < key { node::proposed::RIGHT } else { node::proposed::LEFT }));
        depth += 1;
    }
    Address::NULL
}

/// A faction whose node the tree finds under the hash the faction itself holds (fpres_listed).
pub fn listed(anchor: Address, faction_at: Address) -> bool {
    let n = c_api::node_of(faction_at);
    let key = word(n.offset(node::proposed::KEY));
    key == word(faction_at.offset(faction::proposed::ID_HASH)) && find(anchor, key) == n
}

/// The bytes at `at` equal `bytes`, compared in order with plain loads (C's memcmp == 0).
pub fn bytes_equal(at: Address, bytes: &[u8]) -> bool {
    bytes.iter().enumerate().all(|(i, &b)| at.offset(i).load_plain::<u8>() == b)
}

/// A faction with this short id (fpres_named).
pub fn named(faction_at: Address, id: &[u8]) -> bool {
    let n = id.len() as u64;
    let size = word(faction_at.offset(faction::proposed::NAME_SIZE));
    let capacity = word(faction_at.offset(faction::proposed::ID_CAPACITY));
    n < SHORT_TEXT
        && size == n
        && capacity < SHORT_TEXT
        && bytes_equal(faction_at.offset(faction::proposed::ID), id)
        && word(faction_at.offset(faction::proposed::ID_HASH)) == hash(id)
}
