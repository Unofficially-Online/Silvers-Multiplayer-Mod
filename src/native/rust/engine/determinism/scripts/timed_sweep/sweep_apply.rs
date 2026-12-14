//! One read of an object's influences through X4's sweep (C: tsw_dispatch, tsw_mix).
use x4::c::{Opaque, c_uint};
use x4::data::influence_list;
use x4::{Address, Ordering};

use super::c_api;
use super::scope_resolve::scope;
use super::state::STATE;
use super::types::{HASH_SEED, MIX_WORD, MODE_ON, SweepFn};

/// C's tsw_mix: one value folded into the hash word.
pub fn mix(h: u64, v: u64) -> u64 {
    h ^ v.wrapping_add(MIX_WORD).wrapping_add(h << 6).wrapping_add(h >> 2)
}

/// The list's next sweep time, None when unreadable (C's read_local of 8 bytes).
fn next_sweep(list: Opaque) -> Option<f64> {
    Address::new(list.value()).offset(influence_list::NEXT_SWEEP).read::<f64>()
}

/// X4's sweep: the test's stand-in, else the trampoline on the hook's page.
fn original() -> SweepFn {
    STATE.original_test.get().or_else(|| c_api::trampoline()).expect("tsw_dispatch: original")
}

/// X4's entry, hooked: not due -> X4 at once; due in a client's own scope -> skipped (on) or swept and rowed
/// (observe); due in the simulation -> swept and summed into the hash.
pub fn dispatch(list: Opaque) {
    let original = original();
    let now = c_api::now();
    let mut next = 0.0;
    let due = match now {
        Some(now) if list.value() != 0 => match next_sweep(list) {
            Some(value) => {
                next = value;
                // C's `next > *now` leaves a NaN on either side due.
                let later = next > now.get();
                !later
            }
            None => false,
        },
        _ => false,
    };
    let Some(now) = now.filter(|_| due) else {
        STATE.passed.fetch_add(1, Ordering::SeqCst);
        original(list);
        return;
    };
    let t = now.get();
    let by = scope();
    if by >= 0 {
        STATE.local.fetch_add(1, Ordering::SeqCst);
        STATE.by[by.unsigned_abs() as usize].fetch_add(1, Ordering::SeqCst);
        if STATE.mode.get() == MODE_ON {
            return;
        }
        original(list);
        let after = next_sweep(list).unwrap_or(0.0);
        c_api::row_write(by.unsigned_abs() as c_uint, next, t, after, 1);
        return;
    }
    original(list);
    let after = next_sweep(list).unwrap_or(0.0);
    STATE.sim.fetch_add(1, Ordering::SeqCst);
    let (tb, ab) = (t.to_bits(), after.to_bits());
    loop {
        let was = STATE.hash.load(Ordering::SeqCst);
        let add = mix(mix(mix(HASH_SEED, c_api::stats_issued()), tb), ab);
        let sum = (was as u64).wrapping_add(add) as i64;
        if STATE.hash.compare_exchange(was, sum, Ordering::SeqCst, Ordering::SeqCst).is_ok() {
            break;
        }
    }
}
