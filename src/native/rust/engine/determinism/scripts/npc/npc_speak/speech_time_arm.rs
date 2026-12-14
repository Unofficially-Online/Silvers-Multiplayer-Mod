//! Arming speech on the game clock: on the UI thread before the first gated frame, the audio-finished patch
//! (kept C) put in for speech time alone when the experiment has not; a loading-UI reload re-arms the owned patch.
use x4::{Ordering, os};

use super::c_api;
use super::state::STATE;

/// Arm speech time; whether it is armed with its patch in a running session (C's speech_time_arm).
pub fn speech_time_arm() -> bool {
    let deadline = &STATE.deadline;
    if deadline.time_armed.load(Ordering::SeqCst) != 0 {
        return c_api::stats_active() != 0 && c_api::deadline_installed() != 0;
    }
    if c_api::stats_active() == 0
        || c_api::boot_mode() == 0
        || c_api::boot_phase() != 0
        || c_api::stats_issued() != 0
        || os::thread_id() != c_api::ui_thread()
    {
        return false;
    }
    if c_api::deadline_installed() == 0 && c_api::deadline_patch(0) == 0 {
        return false;
    }
    deadline.time_armed.swap(1, Ordering::SeqCst);
    true
}
