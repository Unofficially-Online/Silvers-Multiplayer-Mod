//! gate.timer_resolution(ms): a process timer period through winmm, loaded at run time (C's
//! timer_resolution_arm).
use core::ffi::c_uint;

use x4::os;

use super::c_api::{gate_active, ui_thread};
use super::state::STATE;
use super::types::{PERIOD_MS_MAX, PERIOD_MS_MIN, TimerPeriodFn};

/// "winmm.dll" in UTF-16 with its terminating 0.
const WINMM: [u16; 10] = {
    let name = b"winmm.dll\0";
    let mut wide = [0u16; 10];
    let mut i = 0;
    while i < wide.len() {
        wide[i] = name[i] as u16;
        i += 1;
    }
    wide
};

/// Sets the period once, after the start, on the UI thread; armed again only with the same period.
pub fn arm(ms: c_uint) -> bool {
    if STATE.period_active.get() != 0 {
        return STATE.period_ms.get() == ms;
    }
    if !gate_active() || !(PERIOD_MS_MIN..=PERIOD_MS_MAX).contains(&ms) || os::thread_id() != ui_thread() {
        return false;
    }
    let Some(winmm) = os::load_library(&WINMM) else {
        return false;
    };
    let begin = period_call(winmm, c"timeBeginPeriod");
    STATE.end_period.set(period_call(winmm, c"timeEndPeriod"));
    let Some(begin) = begin else {
        return false;
    };
    // TIMERR_NOERROR is 0.
    if STATE.end_period.get().is_none() || begin(ms) != 0 {
        return false;
    }
    STATE.period_ms.set(ms);
    STATE.period_active.set(1);
    true
}

/// winmm's export `name` as a period call, None when missing.
fn period_call(winmm: x4::Address, name: &core::ffi::CStr) -> Option<TimerPeriodFn> {
    os::export_of(winmm, name).and_then(|entry| entry.as_c_fn::<TimerPeriodFn>())
}
