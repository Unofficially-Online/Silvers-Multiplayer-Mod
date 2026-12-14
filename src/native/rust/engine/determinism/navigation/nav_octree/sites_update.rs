//! Validate each instruction against the original target or the stub this gate owns.
use x4::{Address, image};

use super::state::STATE;
use super::types::{BASE_SITES, DEADLINE, INVALIDATE, PIN_BYTES, Pins, REQUEST, SITES};
use super::{c_api as c, stubs_write};

/// A near call or jump with a four-byte displacement.
const INSTRUCTION: usize = 5;

/// Install the lookup and creation path before the worker can start a new build or request.
const ORDER: [usize; SITES] = [16, 3, 2, 0, 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15];

/// Snapshot collection also needs requests and invalidations in the two observation modes.
fn used(index: usize) -> bool {
    index < BASE_SITES
        || c::mode() >= DEADLINE
        || (c::snapshot() != 0 && matches!(c::site_kind(index), REQUEST | INVALIDATE))
}

/// Address immediately following this instruction, in the current image.
pub fn after(index: usize) -> Address {
    image::address(c::site_rva(index)).offset(INSTRUCTION)
}

/// Signed displacement to the supplied target, including the C test's stand-in.
pub fn relative(index: usize, target: Address) -> i32 {
    target.value().wrapping_sub(after(index).value()) as i32
}

/// Displacement to the original cache method.
fn original(index: usize) -> i32 {
    relative(index, image::address(c::site_target(index)))
}

/// Zero for stock, one for ours, negative for a changed or unreadable instruction.
pub fn state(index: usize) -> i32 {
    let mut bytes = [0; INSTRUCTION];
    if !image::address(c::site_rva(index)).read_into(&mut bytes) || bytes[0] != c::site_opcode(index) {
        return -1;
    }
    if bytes[1..] == original(index).to_le_bytes() {
        return 0;
    }
    if !c::stubs.get().is_null() && bytes[1..] == relative(index, stubs_write::stub(index)).to_le_bytes() {
        return 1;
    }
    -1
}

/// Restore only the displacement of each complete, recognized instruction in the pin's copy.
fn pin(group: Pins, index: usize) -> bool {
    let pin = c::pin(group, index);
    let size = pin.size as usize;
    if size > PIN_BYTES {
        return false;
    }
    STATE.pin.with_mut(|buffer| {
        let copy = &mut buffer[..size];
        if !image::address(pin.rva).read_into(copy) {
            return false;
        }
        for i in 0..SITES {
            let rva = c::site_rva(i);
            if rva < pin.rva || rva.wrapping_add(INSTRUCTION as u32) > pin.rva.wrapping_add(pin.size) {
                continue;
            }
            if state(i) < 0 {
                return false;
            }
            let at = (rva - pin.rva) as usize;
            copy[at + 1..at + INSTRUCTION].copy_from_slice(&original(i).to_le_bytes());
        }
        pin.matches(copy)
    })
}

/// Verify each group in its original table order.
fn group_ok(group: Pins) -> bool {
    (0..c::pin_count(group)).all(|index| pin(group, index))
}

/// The snapshot pins precede the extra cache and lookup pins.
pub fn pins() -> bool {
    group_ok(Pins::Base)
        && (c::snapshot() == 0 || group_ok(Pins::Snapshot))
        && (c::mode() < DEADLINE || group_ok(Pins::Deadline))
}

/// Every selected site must point to the native target before arming.
pub fn stock() -> bool {
    (0..SITES).all(|i| !used(i) || state(i) == 0)
}

/// A site already restored by another caller counts as clear. Retain every failed bit for a retry.
pub fn unpatch() -> bool {
    for i in 0..SITES {
        let bit = 1 << i;
        if c::done.get() & bit == 0 {
            continue;
        }
        let current = state(i);
        if current == 0
            || (current == 1 && c::swap_relative(i, relative(i, stubs_write::stub(i)), original(i)))
        {
            c::done.set(c::done.get() & !bit);
        }
    }
    c::done.get() == 0
}

/// Track each successful change before attempting the next one.
pub fn install() -> bool {
    for i in ORDER {
        if used(i) {
            if !c::swap_relative(i, original(i), relative(i, stubs_write::stub(i))) {
                return false;
            }
            c::done.set(c::done.get() | (1 << i));
        }
    }
    true
}

/// All marked sites still address their gate stubs.
pub fn owned() -> bool {
    (0..SITES).all(|i| c::done.get() & (1 << i) == 0 || state(i) == 1)
}
