//! How many entries hold our jump, for the status row and the tests.
use super::c_api;
use super::state::STATE;

/// The entries holding our jump (uiguard_installed_count).
pub fn count_installed() -> u32 {
    let mut n = 0u32;
    for i in 0..c_api::guard_count() {
        n = n.wrapping_add(u32::from(STATE.on.at(i as usize)));
    }
    n
}
