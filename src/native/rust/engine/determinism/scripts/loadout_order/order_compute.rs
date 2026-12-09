//! The ID order of a map's nodes or a list's entries (C's ll_sorted): an insertion sort of the names.
use core::cmp::Ordering;

use super::names_read::name_text;
use super::types::{NAME, NODES};

/// C's strcmp of two zero-ended names (unsigned bytes, a prefix sorts first).
fn compare_names(a: &[u8; NAME], b: &[u8; NAME]) -> Ordering {
    name_text(a).cmp(name_text(b))
}

/// `index` := the first `count` names in ascending order (equal names keep their order); false for an empty
/// name or a tie (then `index` holds the order found so far, as in C).
pub fn compute_order(names: &[[u8; NAME]; NODES], count: usize, index: &mut [u8; NODES]) -> bool {
    for i in 0..count {
        let at = i as u8;
        let mut k = i;
        while k > 0 && compare_names(&names[index[k - 1] as usize], &names[at as usize]) == Ordering::Greater
        {
            index[k] = index[k - 1];
            k -= 1;
        }
        index[k] = at;
    }
    for i in 0..count {
        let name = &names[index[i] as usize];
        if name[0] == 0 || (i > 0 && compare_names(&names[index[i - 1] as usize], name) == Ordering::Equal) {
            return false;
        }
    }
    true
}
