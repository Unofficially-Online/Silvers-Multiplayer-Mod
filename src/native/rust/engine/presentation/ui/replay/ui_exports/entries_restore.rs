//! X4's export table entries back at the stop (ux_restore; also a failed arming's take-back): each entry that
//! still holds our stub gets X4's RVA again; stage restore_failed when one cannot be written.
use super::c_api;
use super::state::{STATE, set_stage};

/// Puts X4's entries back; stage "restored", or "restore_failed" and still installed.
pub fn restore() {
    if STATE.installed.get() == 0 {
        return;
    }
    let mut left = 0u32;
    for i in 0..STATE.count.get() {
        let entry = c_api::entry_of(i);
        if entry.load_plain::<u32>() == c_api::stub_rva(i, c_api::image_base())
            && c_api::set_entry(entry, STATE.original.at(i as usize)) == 0
        {
            left += 1;
        }
    }
    if left == 0 {
        STATE.installed.set(0);
        STATE.restored.set(1);
        set_stage(c"restored");
    } else {
        set_stage(c"restore_failed");
    }
}
