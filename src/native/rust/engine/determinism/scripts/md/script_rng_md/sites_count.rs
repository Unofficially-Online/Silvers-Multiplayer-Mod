//! How many calls are aimed at the thunk.
use super::state::STATE;

/// The installed calls (C's md_timed_sites_installed).
pub fn sites_count() -> u32 {
    STATE.installed.load().iter().map(|&on| u32::from(on != 0)).sum()
}
