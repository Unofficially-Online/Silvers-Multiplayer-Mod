//! Key state and the foreground check.
use x4::os;

use super::state::STATE;

/// Whether this process has the foreground window: with two X4 windows on one PC only one reacts.
pub fn foreground() -> bool {
    let forced = STATE.foreground_override.get();
    if forced != 0 {
        return forced > 0;
    }
    os::foreground_window_is_ours()
}

/// The key's state for the UI (the system's bits as an unsigned 16-bit value), or -1 for a virtual key outside
/// 1..254. 0 while another window is in front: the system is not asked then.
pub fn key_state(vk: i32) -> i32 {
    if !(1..=254).contains(&vk) {
        return -1;
    }
    if !foreground() {
        return 0;
    }
    let bits = match STATE.key_override.get() {
        Some(replacement) => replacement(vk),
        None => os::async_key_state(vk),
    };
    i32::from(bits as u16)
}
