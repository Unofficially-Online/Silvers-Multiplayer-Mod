//! Whether every installed call still holds our block.
use super::c_api;
use super::state::STATE;
use super::types::SITES;

/// Every installed call's 16-byte block equals the patched one (C's md_timed_owned); checked every gate tick.
pub fn sites_verify() -> bool {
    (0..SITES).all(|i| STATE.installed.at(i) == 0 || c_api::holds_patched(i))
}
