//! Install and restore the two RunPass job loads and the word holding the leader-flag displacement.
use x4::c::flag;
use x4::patch::swap_code;
use x4::{image, os};

use super::types::BUDGET_BIT;
use super::x4_needs::{DISP_BYTE, FLAG, JOB, LOADS, PAD, READ_WORD};
use super::{c_api, pins_verify};

/// One aligned window containing a RunPass callback load.
type Window = [u8; 16];

/// Change the read word in one protected exchange, also used by the joiner's admission.
pub fn swap_read(site: u32, expected: u64, value: u64) -> bool {
    swap_code(image::address(site), expected, value)
}

/// Switch from the leader's live byte to the pass copy.
pub fn move_read() -> bool {
    swap_read(READ_WORD, c_api::read_original.get(), c_api::read_patched.get())
}

/// Aim a callback load at the wrapper only when the displacement fits in a signed word.
fn aim(index: u32, site: u32, offset: usize) -> bool {
    let Some(wrapper) = JOB.code() else {
        return false;
    };
    let after = image::address(site).offset(offset + size_of::<i32>());
    let distance = (wrapper.address().value() as i64).wrapping_sub(after.value() as i64);
    let Ok(relative) = i32::try_from(distance) else {
        return false;
    };
    let mut window = c_api::original(index).load_plain::<Window>();
    window[offset..offset + size_of::<i32>()].copy_from_slice(&relative.to_le_bytes());
    c_api::patched(index).store_plain(window);
    true
}

/// Save both callback windows before the read word, then verify the live displacement before changing it.
fn prepare() -> bool {
    for (i, (site, _)) in LOADS.into_iter().enumerate() {
        c_api::original(i as u32).store_plain(image::address(site).load_plain::<Window>());
    }
    let original = image::address(READ_WORD).load_plain::<u64>();
    c_api::read_original.set(original);
    let mut bytes = original.to_le_bytes();
    if bytes[DISP_BYTE] != FLAG as u8
        || image::address(READ_WORD + bytes.len() as u32).load_plain::<u8>() != (FLAG >> 8) as u8
    {
        return false;
    }
    for (i, (site, offset)) in LOADS.into_iter().enumerate() {
        if !aim(i as u32, site, offset) {
            return false;
        }
    }
    bytes[DISP_BYTE] = PAD as u8;
    c_api::read_patched.set(u64::from_le_bytes(bytes));
    true
}

/// Check the boot gate and pathing prerequisites before inspecting the pinned code.
fn ready() -> bool {
    c_api::stats_active() != 0
        && c_api::boot_mode() != 0
        && c_api::boot_phase() == 0
        && c_api::stats_issued() == 0
        && os::thread_id() == c_api::ui_thread()
        && JOB.code().is_some()
        && os::cpu_has_cmpxchg16b()
        && c_api::travel_installed() == 0
        && c_api::path_installed() != 0
        && c_api::path_options() & 1 != 0
        && c_api::path_det_mask() & BUDGET_BIT != 0
        && pins_verify::pins()
        && JOB.ready()
}

/// Install the completion wrappers only, preserving the first pass's live leader read.
pub fn arm() -> i32 {
    if c_api::installed.get() != 0 {
        return c_api::stats_active();
    }
    if !ready() || !prepare() {
        return 0;
    }
    c_api::installed.set(1);
    c_api::released.set(0);
    c_api::idle.set(0);
    let mut ok = true;
    for (i, (site, _)) in LOADS.into_iter().enumerate() {
        let index = i as u32;
        ok = ok && c_api::install_load(site, index) != 0;
        c_api::set_load(index, flag(ok));
    }
    if !ok {
        restore();
        c_api::installed.set(0);
        return 0;
    }
    c_api::activate(1);
    1
}

/// Restore the read first, then each callback independently, retaining failed sites for a retry.
pub fn restore() {
    if c_api::installed.get() == 0 {
        return;
    }
    c_api::activate(0);
    if c_api::read_installed.get() != 0
        && swap_read(READ_WORD, c_api::read_patched.get(), c_api::read_original.get())
    {
        c_api::read_installed.set(0);
    }
    for (i, (site, _)) in LOADS.into_iter().enumerate() {
        let index = i as u32;
        if c_api::load_installed(index) != 0 && c_api::restore_load(site, index) != 0 {
            c_api::set_load(index, 0);
        }
    }
    let clear =
        c_api::read_installed.get() == 0 && c_api::load_installed(0) == 0 && c_api::load_installed(1) == 0;
    c_api::restored.set(flag(clear));
    if clear {
        c_api::installed.set(0);
    }
}

/// Check the read word appropriate to this pass, then both callback windows in order.
pub fn owned() -> bool {
    if c_api::installed.get() == 0 {
        return true;
    }
    let actual = image::address(READ_WORD).load_plain::<u64>();
    let expected =
        if c_api::read_installed.get() != 0 { c_api::read_patched.get() } else { c_api::read_original.get() };
    actual == expected
        && LOADS.into_iter().enumerate().all(|(i, (site, _))| {
            image::address(site).load_plain::<Window>() == c_api::patched(i as u32).load_plain::<Window>()
        })
}
