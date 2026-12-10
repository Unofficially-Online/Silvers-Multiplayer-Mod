//! The calls given back to X4's check.
use super::c_api;
use super::state::STATE;
use super::types::SITES;

/// Every installed call back to its original block; each success clears its flag; whether all succeeded (C's
/// md_timed_unswap).
pub fn sites_restore() -> bool {
    let mut ok = true;
    for i in 0..SITES {
        if STATE.installed.at(i) != 0 {
            if c_api::swap_out(i) {
                STATE.installed.set_at(i, 0);
            } else {
                ok = false;
            }
        }
    }
    ok
}

/// At the stop: the calls back once armed; `restored` says whether all came back (C's md_timed_restore).
pub fn restore() {
    if STATE.armed.get() == 0 {
        return;
    }
    STATE.restored.set(i32::from(sites_restore()));
}
