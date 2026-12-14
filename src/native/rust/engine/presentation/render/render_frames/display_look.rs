//! The game window's display: its refresh rate and whether the window is in front, looked up every
//! REFRESH_MS on the main thread (C's rf_display_look). No window (a test, a headless host): unknown, focused.
use core::ffi::{c_int, c_uint};

use x4::net;

use super::c_api;
use super::state::STATE;
use super::types::REFRESH_MS;

/// Looks again when REFRESH_MS passed since the last look (or none was made).
pub fn look() {
    let now = net::tick_count_ms();
    if STATE.display_have.get() != 0 && now.wrapping_sub(STATE.display_looked.get()) < REFRESH_MS {
        return;
    }
    STATE.display_looked.set(now);
    STATE.display_have.set(1);
    if STATE.refresh_test.get() != 0 {
        // A test's display: that rate, the window in front.
        STATE.refresh.set(STATE.refresh_test.get());
        STATE.focused.set(1);
        return;
    }
    let mut refresh: c_uint = 0;
    let mut focused: c_int = 0;
    c_api::display_query(&mut refresh, &mut focused);
    STATE.focused.set(focused as c_uint);
    STATE.refresh.set(refresh);
}
