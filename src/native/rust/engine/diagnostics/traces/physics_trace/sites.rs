//! Verify the original image and track ownership of each physical trace hook.
use x4::{Address, image, mem, patch};

use super::c_api as c;
use super::x4_needs::{CALL, UPDATE};

/// Added and persisted listener entries.
pub const SLOTS: u32 = 2;
/// Size of the existing trace stub allocation.
pub const PAGE: usize = 4096;
/// Original call instruction width.
const WIDTH: usize = 5;

/// Signed displacement from the end of the mapped instruction.
pub fn relative(target: Address) -> i32 {
    target.value().wrapping_sub(image::address(CALL).offset(WIDTH).value()) as i32
}

/// Zero for the original, one for the trace and minus one for any other bytes.
pub fn call_state() -> i32 {
    let Some([0xe8, a, b, d, e]) = image::address(CALL).read::<[u8; WIDTH]>() else { return -1 };
    let displacement = i32::from_le_bytes([a, b, d, e]);
    if displacement == relative(image::address(UPDATE)) {
        0
    } else if !c::stub().is_null() && displacement == relative(c::stub()) {
        1
    } else {
        -1
    }
}

/// Normalize only a known displacement in a private copy before verifying the original pins.
pub fn verified() -> bool {
    let mut copy = [0u8; 512];
    for i in 0..c::pins() {
        let start = c::pin_rva(i);
        let size = c::pin_size(i);
        let Some(bytes) = copy.get_mut(..size as usize) else { return false };
        if !image::address(start).read_into(bytes) {
            return false;
        }
        if CALL >= start && CALL + WIDTH as u32 <= start + size {
            if call_state() < 0 {
                return false;
            }
            let displacement = relative(image::address(UPDATE));
            let offset = (CALL - start) as usize + 1;
            bytes[offset..offset + 4].copy_from_slice(&displacement.to_le_bytes());
        }
        if !mem::hash_ok_c(bytes, c::pin_sha(i).as_ptr()) {
            return false;
        }
    }
    true
}

/// Always flush after the second protection attempt, including on failure.
pub fn write() -> bool {
    let page = c::stub();
    let target = c::update_address();
    if patch::protect_code(page, PAGE, patch::PAGE_READWRITE).is_none() {
        return false;
    }
    c::write_page(page, &[0xff, 0x25, 0, 0, 0, 0]);
    c::write_page(page.offset(6), &target.value().to_le_bytes());
    let ok = patch::protect_code(page, PAGE, patch::PAGE_EXECUTE_READ).is_some();
    patch::flush_code(page, PAGE);
    ok
}

/// The original ownership test checks the opcode and the destination pointer.
pub fn stub_owned() -> bool {
    let page = c::stub();
    !page.is_null()
        && page.load_plain::<u8>() == 0xff
        && page.offset(1).load_plain::<u8>() == 0x25
        && page.offset(6).read::<Address>() == Some(c::update_address())
}

/// Use the same native wrapper address that callers and the fixture observe.
pub fn listener(i: u32) -> Address {
    if i == 0 { c::added_address() } else { c::persisted_address() }
}

/// One protected compare-and-exchange at a listener slot.
pub fn swap(i: u32, expected: Address, value: Address) -> bool {
    patch::swap_entry(image::address(c::slot(i)), expected, value)
}

/// Check each original slot before any allocation or exchange.
pub fn originals() -> bool {
    (0..SLOTS).all(|i| image::address(c::slot(i)).load_plain::<Address>() == image::address(c::target(i)))
}

/// Revert only successfully acquired sites, retaining ownership bits for failed attempts.
pub fn unhook() {
    for i in 0..SLOTS {
        let bit = 1 << i;
        if c::swapped() & bit != 0 && swap(i, listener(i), image::address(c::target(i))) {
            c::set_swapped(c::swapped() & !bit);
        }
    }
    if c::call_done.get() != 0
        && ((call_state() == 1 && c::change_call(relative(c::stub()), relative(image::address(UPDATE))))
            || (c::call_done.get() != 0 && call_state() == 0))
    {
        c::call_done.set(0);
    }
}

/// Install both listeners before redirecting the update. A failure unwinds earlier acquisitions.
pub fn acquire() -> bool {
    for i in 0..SLOTS {
        if !swap(i, image::address(c::target(i)), listener(i)) {
            unhook();
            return false;
        }
        c::set_swapped(c::swapped() | (1 << i));
    }
    if !c::change_call(relative(image::address(UPDATE)), relative(c::stub())) {
        unhook();
        return false;
    }
    c::call_done.set(1);
    true
}

/// Verify only outstanding listener bits on a partial restore.
pub fn owned() -> bool {
    if c::installed() == 0 {
        return true;
    }
    for i in 0..SLOTS {
        if c::swapped() & (1 << i) != 0 && image::address(c::slot(i)).load_plain::<Address>() != listener(i) {
            return false;
        }
    }
    (c::call_done.get() == 0 || call_state() == 1) && stub_owned()
}
