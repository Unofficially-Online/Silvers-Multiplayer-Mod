//! gate.full_speed(): this process out of Windows power throttling (C's full_speed_arm).
use core::ffi::c_uint;

use x4::os;

use super::c_api::{SetProcessInformationFn, set_process_information};
use super::state::STATE;
use super::types::{FullSpeedState, MASKS, POWER_THROTTLING_CLASS, STATE_VERSION};

/// "kernel32.dll" in UTF-16 with its terminating 0.
const KERNEL32: [u16; 13] = {
    let name = b"kernel32.dll\0";
    let mut wide = [0u16; 13];
    let mut i = 0;
    while i < wide.len() {
        wide[i] = name[i] as u16;
        i += 1;
    }
    wide
};

/// The flags set (5 or 1; execution speed only before Windows 11), 0 when Windows refuses; later calls keep
/// the first success.
pub fn arm() -> c_uint {
    let flags = STATE.full_speed_flags.get();
    if flags != 0 {
        return flags;
    }
    let Some(set) = os::export(&KERNEL32, c"SetProcessInformation")
        .and_then(|entry| entry.as_c_fn::<SetProcessInformationFn>())
    else {
        return 0;
    };
    for mask in MASKS {
        // Controlled and off: never throttled.
        let mut record = FullSpeedState { version: STATE_VERSION, control_mask: mask, state_mask: 0 };
        if set_process_information(set, POWER_THROTTLING_CLASS, &mut record) {
            STATE.full_speed_flags.set(mask);
            return mask;
        }
    }
    0
}
