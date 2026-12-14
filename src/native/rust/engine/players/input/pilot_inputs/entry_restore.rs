//! Release native dispatch and the request entry before returning the local control share.
use x4::CText;

use super::c_api as c;
use super::controls_apply::Controls;
use super::x4_needs;

/// Record the maximum concurrent calls and leave the route active if restoration is refused.
pub fn restore_using(controls: Controls) {
    if c::armed.get() == 0 {
        return;
    }
    c::restore_native();
    c::publish_live(0);
    let open = c::open_calls();
    if open > c::restore_open.get() {
        c::restore_open.set(open);
    }
    if c::installed.get() != 0 && c::swap_request(c::patched_word.get(), c::original_word.get()) != 0 {
        c::installed.set(0);
        c::set_entry_owner(0);
    }
    controls.release();
    let restored = c::installed.get() == 0
        && c::controls_owned.get() == 0
        && (c::native_armed() == 0 || c::native_restored() != 0);
    c::restored.set(i32::from(restored));
    if c::restored.get() == 0 {
        c::set_stage(CText::of(c"restore_refused"));
    }
}

/// On normal stop use the image refresh and counter with the last controller presence.
pub fn restore() {
    if c::armed.get() != 0 {
        restore_using(x4_needs::release_controls());
    }
}
