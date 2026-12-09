//! The walk's controllers as a sorted address set, published by a flip between two buffers, for
//! nav_refresh_watch's batched split (C: path_det_ptr_order, path_det_set_publish, path_det_set_has).
use x4::{Address, Ordering};

use super::state::{STATE, TABLES};
use super::types::Item;

/// Publish the first `n` items' controllers as the next set, sorted, then flip to it.
pub fn set_publish(items: &[Item], n: usize) {
    let next = 1 - STATE.published.index.load(Ordering::SeqCst);
    TABLES.set.with_mut(|sets| {
        let set = &mut sets[next as usize];
        for i in 0..n {
            set[i] = items[i].controller;
        }
        x4::crt::sort(&mut set[..n], |x, y| if x < y { -1 } else { i32::from(x > y) });
    });
    STATE.published.count[next as usize].swap(n as i32, Ordering::SeqCst);
    STATE.published.index.swap(next, Ordering::SeqCst);
}

/// 1: the controller was in the last published walk; 0 not; -1 no set.
pub fn set_has(controller: Address) -> i32 {
    if STATE.switches.set_on.load(Ordering::Relaxed) == 0 {
        return -1;
    }
    let at = STATE.published.index.load(Ordering::SeqCst) as usize;
    let mut lo: i32 = 0;
    let mut hi: i32 = STATE.published.count[at].load(Ordering::Relaxed) - 1;
    while lo <= hi {
        let mid = lo + (hi - lo) / 2;
        let member = TABLES.set.at(at)[mid as usize];
        if member == controller {
            return 1;
        }
        if member < controller {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    0
}
