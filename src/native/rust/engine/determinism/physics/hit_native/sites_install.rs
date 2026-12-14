//! Ownership of the UpdateFlight call and its private two-page capture stub.
use x4::{Address, CText, gate, os, patch};

use super::super::hit_claims::Policy;
use super::{c_api, x4_needs};

/// Offset of the data page in our own allocation.
pub const DATA: usize = 4096;

/// Cache both the first success and the first failure.
fn pins() -> bool {
    if c_api::PINS.get() == 0 {
        c_api::PINS.set(1);
        x4_needs::check_pins();
    }
    c_api::PINS.get() == 1
}

/// Store the capture register and jump through the adjacent handler word, both RIP-relative.
pub fn stub(code: Address, data: Address) -> Option<[u8; 13]> {
    let store = i32::try_from(data.value().wrapping_sub(code.offset(7).value()) as isize).ok()?;
    let jump = i32::try_from(data.offset(8).value().wrapping_sub(code.offset(13).value()) as isize).ok()?;
    let mut bytes = [0x4c, 0x89, 0x35, 0, 0, 0, 0, 0xff, 0x25, 0, 0, 0, 0];
    bytes[3..7].copy_from_slice(&store.to_le_bytes());
    bytes[9..].copy_from_slice(&jump.to_le_bytes());
    Some(bytes)
}

/// Change the block in one operation, restoring protection and flushing even on a foreign value.
pub fn swap(expected: Address, value: Address) -> bool {
    let at = x4_needs::block();
    let Some(old) = patch::protect_code(at, 16, patch::PAGE_EXECUTE_READWRITE) else {
        return false;
    };
    let expected = expected.load_plain::<[u8; 16]>();
    let ok = patch::cas_block(at, expected, value.load_plain()) == Some(expected);
    patch::protect_code(at, 16, old);
    patch::flush_code(at, 16);
    ok
}

/// Validate the stub before reading the handler word, leaving the captured bullet alone.
pub fn intact() -> bool {
    let code = c_api::PAGE.get();
    if code.is_null() {
        return false;
    }
    let data = code.offset(DATA);
    let Some(wanted) = stub(code, data) else {
        return false;
    };
    code.read() == Some(wanted) && data.offset(8).read::<Address>().is_some_and(|p| p == c_api::handler())
}

/// When installed, require ownership of the entire block, stub and handler.
pub fn owned() -> bool {
    c_api::INSTALLED.get() == 0
        || (x4_needs::block().read::<[u8; 16]>().is_some_and(|b| b == c_api::PATCHED.get()) && intact())
}

/// Record the first ownership loss as a sticky failure for the frame gate.
pub fn check() -> bool {
    if c_api::ARMED.get() == 0 {
        return true;
    }
    if c_api::read_failures() != 0 {
        return false;
    }
    if !owned() {
        c_api::set_stage(CText::of(c"site_changed"));
        c_api::count_failure();
        return false;
    }
    true
}

/// Stop taking new captures first. Keep the page for callers already inside the hook.
pub fn restore() {
    c_api::publish(0);
    if c_api::INSTALLED.get() == 0 {
        return;
    }
    if swap(c_api::patched_block(), c_api::original_block()) {
        c_api::INSTALLED.set(0);
        c_api::RESTORED.set(1);
    } else {
        c_api::set_stage(CText::of(c"restore_foreign"));
    }
}

/// Repeated arming is valid only while active and under the existing policy.
pub fn arm(policy: i32) -> bool {
    if c_api::ARMED.get() != 0 {
        return policy == c_api::POLICY.get() && gate::active();
    }
    if !(Policy::SHOOTER.0..=Policy::FIRST.0).contains(&policy)
        || c_api::pilot_armed() == 0
        || !gate::active()
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || c_api::identities_installed() == 0
        || c_api::delay() == 0
        || os::module_loaded(&b"x4mp_combat.dll\0".map(u16::from))
        || !pins()
    {
        c_api::set_stage(CText::of(c"refused"));
        return false;
    }
    c_api::reset_claims();
    c_api::clear_table();
    c_api::QUEUED.set(0);
    c_api::ORDINAL_TICK.set(u64::MAX);
    c_api::clear_owner();
    c_api::owner().tick.set(u64::MAX);
    if c_api::install() == 0 {
        return false;
    }
    c_api::POLICY.set(policy);
    c_api::ARMED.set(1);
    c_api::set_stage(CText::of(c"armed"));
    c_api::publish(1);
    true
}
