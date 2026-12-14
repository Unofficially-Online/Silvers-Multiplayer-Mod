//! A slot's generic offers: gate.mpp_generate(k) inside slot k's call scope; the root instances made until
//! gate.mpp_generate(0) are slot k's (roots_latch).
use super::c_api;
use super::state::{STATE, count};
use super::types::SLOTS_U32;

/// Begin slot k's generation (k 2..N, inside its scope) or end it (k 0) (mpp_generate).
pub fn generate(k: u32) -> bool {
    if k == 0 {
        STATE.generating.set(0);
        return true;
    }
    if c_api::armed() == 0 || !(2..=SLOTS_U32).contains(&k) || c_api::scope_slot() != k {
        return false;
    }
    STATE.generating.set(k);
    count(&STATE.counts.generations);
    true
}
