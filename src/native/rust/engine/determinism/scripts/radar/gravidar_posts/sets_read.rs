//! Contact sets: the runtime IDs a unit's contact vector holds, sorted for the comparison.
use x4::{Address, crt};

use super::state::{SET_MAX, STATE, count};

/// The runtime IDs of the vector at `vector` into `out`; None when unreadable or past SET_MAX.
pub fn read_set(vector: Address, out: &mut [u64]) -> Option<usize> {
    let bounds = vector.read::<[usize; 2]>()?;
    if bounds[1] < bounds[0] || ((bounds[1] - bounds[0]) & (size_of::<u64>() - 1)) != 0 {
        return None;
    }
    let n = (bounds[1] - bounds[0]) / size_of::<u64>();
    if n > SET_MAX {
        count(&STATE.oversize);
        return None;
    }
    if n != 0 && !Address::new(bounds[0]).read_slice(&mut out[..n]) {
        return None;
    }
    Some(n)
}

/// C's comparator of two IDs: -1, 0 or 1.
fn order(a: &u64, b: &u64) -> i32 {
    i32::from(a > b) - i32::from(a < b)
}

/// Sorts the first `n` IDs when they are not sorted yet.
pub fn sort(values: &mut [u64], n: usize) {
    for i in 1..n {
        if values[i - 1] > values[i] {
            crt::sort(&mut values[..n], order);
            return;
        }
    }
}

/// `id` is among the first `n` (sorted) IDs.
pub fn has(values: &[u64], n: usize, id: u64) -> bool {
    n != 0 && crt::search(&id, &values[..n], order).is_some()
}
