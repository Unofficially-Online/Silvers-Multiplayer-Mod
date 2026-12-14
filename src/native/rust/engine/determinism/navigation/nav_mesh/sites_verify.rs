//! Check call targets and reconstruct each pinned function with its original call bytes.
use x4::{Address, image};

use super::state::STATE;
use super::types::{SITES, WAIT_SITE};
use super::{c_api as c, watch_install};

/// Resolve the site's current image address through the active build table.
pub fn address(i: u32) -> Address {
    image::address(c::site_rva(i))
}

/// The displacement starts at the instruction's end, including the longer import call.
pub fn next(i: u32) -> Address {
    address(i).offset(c::site_length(i) as usize)
}

/// Compare the low signed word exactly as it appears in the call.
pub fn relative(i: u32, target: Address) -> i32 {
    target.value().wrapping_sub(next(i).value()) as i32
}

/// The original target may be a function or an import cell.
pub fn original(i: u32) -> i32 {
    relative(i, image::address(c::site_target(i)))
}

/// One jump per site, except the wait slot which holds only the pointer.
pub fn stub(i: u32) -> Address {
    c::stubs.get().offset(32 * i as usize)
}

/// Assemble the original instruction without overwriting a sixth byte for a direct call.
fn instruction(i: u32) -> ([u8; 6], usize) {
    let displacement = original(i).to_le_bytes();
    let mut bytes = [0; 6];
    let length = if c::site_length(i) == 5 {
        bytes[0] = 0xe8;
        5
    } else {
        bytes[..2].copy_from_slice(&[0xff, 0x15]);
        6
    };
    bytes[length - 4..length].copy_from_slice(&displacement);
    (bytes, length)
}

/// The native site test prepares a stand-in image using the exact bytes of each call.
pub fn write_original(i: u32, out: Address) {
    let (bytes, length) = instruction(i);
    if length == 5 {
        out.store_plain(bytes[0]);
    } else {
        out.store_plain(bytes[0]);
        out.offset(1).store_plain(bytes[1]);
    }
    let word: [u8; 4] = bytes[length - 4..length].try_into().expect("site word");
    out.offset(length - 4).store_plain(word);
}

/// Original is zero, the installed stub is one, and unreadable or foreign bytes are negative.
pub fn state(i: u32) -> i32 {
    let length = c::site_length(i) as usize;
    let mut bytes = [0; 6];
    if !address(i).read_into(&mut bytes[..length])
        || (length == 5 && bytes[0] != 0xe8)
        || (length != 5 && bytes[..2] != [0xff, 0x15])
    {
        return -1;
    }
    let displacement = i32::from_le_bytes(bytes[length - 4..length].try_into().expect("site word"));
    if displacement == original(i) {
        0
    } else if !c::stubs.get().is_null() && displacement == relative(i, stub(i)) {
        1
    } else {
        -1
    }
}

/// Recheck live sites after reading the complete block. Foreign sites always refuse the pin.
fn restore_calls(start: u32, bytes: &mut [u8]) -> bool {
    let end = start.wrapping_add(bytes.len() as u32);
    for i in 0..SITES {
        let at = c::site_rva(i);
        if at < start || at.wrapping_add(c::site_length(i)) > end {
            continue;
        }
        if state(i) < 0 {
            return false;
        }
        let (call, length) = instruction(i);
        let offset = (at - start) as usize;
        bytes[offset..offset + length].copy_from_slice(&call[..length]);
    }
    let at = watch_install::BOUNDS;
    if c::bounds_installed.get() != 0 && at >= start && at + 6 <= end {
        let offset = (at - start) as usize;
        let target = &mut bytes[offset..offset + 5];
        if *target == c::bounds_patch.get() {
            target.copy_from_slice(&c::bounds_call()[..5]);
        }
    }
    true
}

/// The pinned byte ranges and expected hashes are shared with the native test image.
pub fn pins_ok() -> bool {
    STATE.copy.with_mut(|copy| {
        (0..c::pin_count()).all(|p| {
            let Some(bytes) = copy.get_mut(..c::pin_size(p) as usize) else {
                return false;
            };
            let start = c::pin_rva(p);
            image::address(start).read_into(bytes) && restore_calls(start, bytes) && c::check_hash(p, bytes)
        })
    })
}

/// The wait's import slot is data. All other stubs must start with an indirect jump.
pub fn stubs_owned() -> bool {
    for i in 0..SITES {
        let at = stub(i);
        let target = if i == WAIT_SITE { at } else { at.offset(6) };
        let Some(pointer) = target.read::<Address>() else {
            return false;
        };
        if pointer != c::target(i) {
            return false;
        }
        if i != WAIT_SITE && (at.load_plain::<u8>() != 0xff || at.offset(1).load_plain::<u8>() != 0x25) {
            return false;
        }
    }
    true
}
