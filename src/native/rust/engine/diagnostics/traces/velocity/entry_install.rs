//! Ownership of NavigationController's SetVelocity slot from boot until the stop.
use x4::data::navigation_controller::{function, proposed};
use x4::{Address, gate, image, os, patch};

use super::{c_api, x4_needs};

/// Change the vtable entry only if the expected pointer still owns it.
pub fn swap(expected: Address, value: Address) -> bool {
    patch::swap_entry(image::address(proposed::site::VTABLE_SET_VELOCITY.rva), expected, value)
}

/// Refuse a competing fixed-tick module or a different SetVelocity entry.
pub fn install() -> bool {
    if gate::boot_mode() == 0
        || os::module_loaded(&b"x4lan_fixedtick_64.dll\0".map(u16::from))
        || !x4_needs::velocity_matches()
        || !swap(function::SET_VELOCITY.entry(), c_api::wrapper())
    {
        return false;
    }
    c_api::set_installed(1);
    true
}

/// A failed swap leaves the installed flag set for the gate's stop report.
pub fn restore() {
    if c_api::installed() != 0 {
        let restored = swap(c_api::wrapper(), function::SET_VELOCITY.entry());
        c_api::set_restored(i32::from(restored));
        if c_api::restored() != 0 {
            c_api::set_installed(0);
        }
    }
}
