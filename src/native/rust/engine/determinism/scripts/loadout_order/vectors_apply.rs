//! The two lists put in ID order in place: the ware list X4's ware sort leaves in address order (a small vector),
//! and the pick's candidates (a std::vector of candidate entries built from a map by address).
use x4::Address;
use x4::data::{equipment_candidate, small_vector, std_vector};

use super::c_api::ware_id;
use super::calls_apply::fail;
use super::names_read::{name_text, read_macro_name};
use super::order_compute::compute_order;
use super::types::{CANDIDATE_BYTES, NAME, NODES};

/// Bytes of one ware pointer in the list.
const WORD: usize = size_of::<u64>();

/// The ware list (its items inline while the capacity is the inline one) re-sorted by ware ID; a list over NODES
/// wares or with an unnamed or repeated ware is a failure, the list unchanged.
pub fn apply_canonical_wares(vector: Address) {
    let capacity = vector.offset(small_vector::CAPACITY).load_plain::<u64>();
    let count = vector.offset(small_vector::COUNT).load_plain::<u64>();
    if count < 2 {
        return;
    }
    if count > NODES as u64 {
        fail(c"nodes");
        return;
    }
    let count = count as usize;
    let items = if capacity == u64::from(small_vector::proposed::INLINE_CAPACITY) {
        vector.offset(small_vector::proposed::ITEMS)
    } else {
        vector.offset(small_vector::proposed::ITEMS).load_plain::<Address>()
    };
    let mut copy = [0u64; NODES];
    let mut names = [[0u8; NAME]; NODES];
    let mut index = [0u8; NODES];
    for i in 0..count {
        copy[i] = items.offset(i * WORD).load_plain::<u64>();
        ware_id(Address::new(copy[i] as usize), &mut names[i]);
        if name_text(&names[i]) == b"?" {
            names[i][0] = 0;
        }
    }
    if !compute_order(&names, count, &mut index) {
        fail(c"name");
        return;
    }
    for i in 0..count {
        items.offset(i * WORD).store_plain(copy[index[i] as usize]);
    }
}

/// The candidates sorted whole by their macro's ID; None when sorted (or fewer than two), else why not ("nodes",
/// "name") and the list unchanged. Also order_canon.h's.
pub fn apply_sorted_candidates(vector: Address) -> Option<&'static core::ffi::CStr> {
    let begin = vector.offset(std_vector::proposed::BEGIN).load_plain::<Address>();
    let end = vector.offset(std_vector::proposed::END).load_plain::<Address>();
    let count = end.value().wrapping_sub(begin.value()) / CANDIDATE_BYTES;
    if count < 2 {
        return None;
    }
    if count > NODES {
        return Some(c"nodes");
    }
    let mut names = [[0u8; NAME]; NODES];
    let mut index = [0u8; NODES];
    let mut copy = [[0u8; CANDIDATE_BYTES]; NODES];
    for i in 0..count {
        let entry = begin.offset(i * CANDIDATE_BYTES);
        copy[i] = entry.load_plain::<[u8; CANDIDATE_BYTES]>();
        let macro_object = entry.offset(equipment_candidate::proposed::MACRO).load_plain::<Address>();
        read_macro_name(macro_object, &mut names[i]);
    }
    if !compute_order(&names, count, &mut index) {
        return Some(c"name");
    }
    for i in 0..count {
        begin.offset(i * CANDIDATE_BYTES).store_plain(copy[index[i] as usize]);
    }
    None
}

/// The candidates put in ID order; a list that cannot be is a failure.
pub fn apply_canonical_candidates(vector: Address) {
    if let Some(why) = apply_sorted_candidates(vector) {
        fail(why);
    }
}
