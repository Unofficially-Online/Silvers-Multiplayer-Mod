//! The engine reads of slot 6: a slot's bank words (slot 1 X4's own bank, slots 2..N their stores in
//! players/slots/pilot_slots.h's order), its autopilot and its processed control channels.
use core::ffi::{c_int, c_uint};

use x4::image;

use super::c_api::{self, PILOT_SLOTS, STORE_MAX};
use super::types::{BANK_AUTOPILOT, BANK_FLIGHT, BANK_LINEAR, BANK_ROT, BANK_THROTTLE, CHANNELS};

/// The store offset of the image bytes at `address`..+`size` in a slot's store, or -1 (C's opred_store_offset).
pub fn store_offset(address: u32, size: u32) -> c_int {
    let mut n: u32 = 0;
    for i in 0..c_api::region_count() {
        if c_api::region_in_store(i) == 0 {
            continue;
        }
        let (offset, region_size) = (c_api::region_offset(i), c_api::region_size(i));
        // C's unsigned arithmetic, wrapping as it does.
        if address >= offset && address.wrapping_add(size) <= offset.wrapping_add(region_size) {
            return n.wrapping_add(address).wrapping_sub(offset) as c_int;
        }
        n = n.wrapping_add(region_size);
    }
    -1
}

/// Slot `slot`'s bank bytes at the image `address` into `out` (C's opred_bank_read); false unread.
pub fn read(slot: c_uint, address: u32, out: &mut [u8]) -> bool {
    if slot == 1 {
        let base = c_api::native_base();
        return !base.is_null() && image::address_in(base, address).read_into(out);
    }
    if slot < 2 || slot as usize > PILOT_SLOTS || c_api::slot_seated(slot) == 0 {
        return false;
    }
    let size = out.len() as u32;
    let at = store_offset(address, size);
    if at < 0 || (at as u32).wrapping_add(size) > STORE_MAX {
        return false;
    }
    c_api::store_copy(slot, at as u32, out);
    true
}

/// 1 while the slot's autopilot flies, 0 not, 2 unread (C's opred_autopilot).
pub fn autopilot(slot: c_uint) -> c_uint {
    let mut target = [0u8; 8];
    if read(slot, BANK_AUTOPILOT, &mut target) { c_uint::from(u64::from_ne_bytes(target) != 0) } else { 2 }
}

/// The three floats of a 12-byte bank read.
fn floats3(bytes: &[u8; 12]) -> [f32; 3] {
    let lane =
        |k: usize| f32::from_ne_bytes([bytes[4 * k], bytes[4 * k + 1], bytes[4 * k + 2], bytes[4 * k + 3]]);
    [lane(0), lane(1), lane(2)]
}

/// The slot's processed channels after this tick's update and its flight control (C's opred_controls); false
/// when a read fails or a channel is not finite (`u` then written as far as C writes it).
pub fn controls(slot: c_uint, u: &mut [f64; CHANNELS], flight: &mut c_uint) -> bool {
    let (mut rot, mut throttle, mut linear, mut on) = ([0u8; 12], [0u8; 4], [0u8; 12], [0u8; 1]);
    if !read(slot, BANK_ROT, &mut rot)
        || !read(slot, BANK_THROTTLE, &mut throttle)
        || !read(slot, BANK_LINEAR, &mut linear)
        || !read(slot, BANK_FLIGHT, &mut on)
    {
        return false;
    }
    let (rot, linear) = (floats3(&rot), floats3(&linear));
    u[0] = f64::from(rot[0]);
    u[1] = f64::from(rot[1]);
    u[2] = f64::from(rot[2]);
    u[3] = f64::from(f32::from_ne_bytes(throttle));
    u[4] = f64::from(linear[0]);
    u[5] = f64::from(linear[1]);
    u[6] = f64::from(linear[2]);
    if u.iter().any(|c| !c.is_finite()) {
        return false;
    }
    *flight = c_uint::from(on[0] != 0);
    true
}
