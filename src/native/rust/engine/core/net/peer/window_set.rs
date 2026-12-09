//! The peer window m (gate.peer_links): -1 off, else 0..8-k with protocol 4 (k >= 1); kept over gate restarts.
use crate::core::net::wire::LOOKAHEAD_MAX;

use super::c_api::{window_k, wire_version};
use super::state::STATE;

/// True while peer links are configured on (C's peer_on).
pub fn is_on() -> bool {
    STATE.window.get() >= 0
}

/// True when `m` fits the wire settings: protocol 3 framing with a window k >= 1 and k + m <= 8.
fn fits(m: i32) -> bool {
    wire_version() == 3 && window_k() >= 1 && window_k().wrapping_add(m as u32) <= LOOKAHEAD_MAX
}

/// Sets the window before the start (C's peer_links_configure, UI thread): false refused; once started only the
/// same m answers true and nothing is written.
pub fn set_window(m: i32, started: bool) -> bool {
    let valid = m == -1 || (m >= 0 && fits(m));
    if started {
        return valid && m == STATE.window.get();
    }
    if !valid {
        return false;
    }
    STATE.window.set(m);
    true
}

/// True when the configured window still fits the wire settings at the start (C's peer_config_ok).
pub fn is_window_ok() -> bool {
    let m = STATE.window.get();
    m < 0 || fits(m)
}
