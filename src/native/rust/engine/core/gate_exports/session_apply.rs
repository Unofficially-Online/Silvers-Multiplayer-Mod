//! Seal an admitted tick and finish the session on the UI thread.
use x4::{CText, os};

use super::c_api;

/// Publish the digest before the tick. A report for the same tick must repeat the same bytes.
pub fn report(tick: u64, hash: CText) -> bool {
    if c_api::active() == 0
        || c_api::accept_ui() == 0
        || tick != c_api::issued()
        || c_api::valid_digest(hash) == 0
    {
        return false;
    }
    if c_api::reported() == tick {
        return c_api::matches_digest(hash) != 0;
    }
    c_api::set_digest(hash);
    c_api::set_reported(tick);
    true
}

/// Only the current UI thread may stop the gate, even when another thread could adopt it.
pub fn stop() -> bool {
    if os::thread_id() != c_api::ui_thread() {
        return false;
    }
    c_api::finish(1);
    c_api::restored() != 0
}
