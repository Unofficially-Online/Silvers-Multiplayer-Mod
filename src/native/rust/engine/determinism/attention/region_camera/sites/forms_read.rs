//! Recognize a native, redirected or foreign instruction at a camera site.
use x4::{Address, image, patch};

use super::super::c_api;
use super::super::types::{CALL_STRIDE, JUMP_STRIDE, JUMP_STUBS, SITES, THUNK_SIZE, THUNKS, object};
use super::super::x4_needs::{CALL_SITES, JUMP_SITES, LOADS};
use super::page_slots;

/// Unrecognized or unreadable code must never be overwritten.
pub const FOREIGN: i32 = -1;
/// The native instruction for this build.
pub const ORIGINAL: i32 = 0;
/// A redirected load, call or jump.
pub const DIRECT: i32 = 1;
/// A policy thunk replaces a whole load.
pub const POLICY: i32 = 2;

/// Compute the load displacement from the end of the seven-byte instruction.
pub fn disp_to(rva: u32, target: Address) -> i32 {
    c_api::displacement(rva, 7, target)
}

/// Compute a call or jump displacement from the end of its five-byte branch.
pub fn rel_to(rva: u32, target: Address) -> i32 {
    c_api::displacement(rva, 5, target)
}

/// Call stubs have fixed spacing, including those with no argument moves.
pub fn stub(i: u32) -> Address {
    c_api::stubs().offset(CALL_STRIDE.wrapping_mul(i) as usize)
}

/// The policy area is packed in table order, skipping every site without an object.
pub fn thunk(i: u32) -> Option<Address> {
    if c_api::stubs().is_null() || i as usize >= SITES || c_api::site_object(i) == object::NONE {
        return None;
    }
    let index = (0..i).filter(|&j| c_api::site_object(j) != object::NONE).count();
    Some(c_api::stubs().offset(THUNKS + index * THUNK_SIZE))
}

/// Look up the jump stub only after its page has been allocated.
pub fn jump_stub(i: u32) -> Option<Address> {
    if c_api::stubs().is_null() {
        return None;
    }
    Some(c_api::stubs().offset(JUMP_STUBS + JUMP_STRIDE.wrapping_mul(i) as usize))
}

/// Reconstruct a native load from its prefix and the running build's global address.
pub fn original(i: u32) -> [u8; 7] {
    let site = LOADS.at(i as usize);
    let mut bytes = [0; 7];
    bytes[..3].copy_from_slice(&site.prefix);
    bytes[3..].copy_from_slice(&disp_to(site.rva, image::address(page_slots::target(i))).to_ne_bytes());
    bytes
}

/// The remaining two bytes are a single two-byte no-op after either kind of branch.
fn padded(branch: [u8; 5]) -> [u8; 7] {
    let [op, a, b, c, d] = branch;
    [op, a, b, c, d, 0x66, 0x90]
}

/// Leave the caller's output alone when no policy thunk exists.
pub fn policy_form(i: u32) -> Option<[u8; 7]> {
    let code = thunk(i)?;
    let distance = rel_to(LOADS.at(i as usize).rva, code);
    Some(padded(patch::call_bytes(i64::from(distance))))
}

/// Leave the caller's output alone without a jump page.
pub fn jump_form(i: u32) -> Option<[u8; 7]> {
    let code = jump_stub(i)?;
    let distance = rel_to(JUMP_SITES.at(i as usize).rva, code);
    Some(padded(patch::jump_bytes(i64::from(distance))))
}

/// Use the build-specific replacement even for a partially overwritten longer instruction.
pub fn jump_original(i: u32) -> [u8; 7] {
    let jump = JUMP_SITES.at(i as usize);
    let mut bytes = [0; 7];
    bytes.copy_from_slice(image::expect_bytes(jump.rva, &jump.original));
    bytes
}

/// Recognize the full policy form before comparing the prefix and displacement of a load.
pub fn site_state(i: u32) -> i32 {
    let site = LOADS.at(i as usize);
    let Some(now) = image::address(site.rva).read::<[u8; 7]>() else {
        return FOREIGN;
    };
    if policy_form(i) == Some(now) {
        return POLICY;
    }
    if now[..3] != site.prefix {
        return FOREIGN;
    }
    let displacement = i32::from_ne_bytes([now[3], now[4], now[5], now[6]]);
    if displacement == disp_to(site.rva, image::address(page_slots::target(i))) {
        ORIGINAL
    } else if !c_api::page().is_null() && displacement == disp_to(site.rva, page_slots::slot(i)) {
        DIRECT
    } else {
        FOREIGN
    }
}

/// A matching displacement only counts after checking the call opcode.
pub fn call_state(i: u32) -> i32 {
    let call = CALL_SITES.at(i as usize);
    let Some([0xe8, a, b, c, d]) = image::address(call.rva).read::<[u8; 5]>() else {
        return FOREIGN;
    };
    let displacement = i32::from_ne_bytes([a, b, c, d]);
    if displacement == rel_to(call.rva, image::address(call.target)) {
        ORIGINAL
    } else if !c_api::stubs().is_null() && displacement == rel_to(call.rva, stub(i)) {
        DIRECT
    } else {
        FOREIGN
    }
}

/// Check the running build's original jump before the installed form.
pub fn jump_state(i: u32) -> i32 {
    let jump = JUMP_SITES.at(i as usize);
    let Some(now) = image::address(jump.rva).read::<[u8; 7]>() else {
        return FOREIGN;
    };
    if now == jump_original(i) {
        ORIGINAL
    } else if jump_form(i) == Some(now) {
        DIRECT
    } else {
        FOREIGN
    }
}
