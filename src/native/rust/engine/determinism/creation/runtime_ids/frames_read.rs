//! The X4 return addresses of an allocation, innermost first: the whole walk once sealed or inside a load effect,
//! before that (a million allocations) only the direct caller.
use x4::Address;

use super::c_api;
use super::state::STATE;
use super::types::STACK;

/// The frames into `frames`; their count (C's rid_frames_of).
pub fn frames_of(caller: Address, frames: &mut [u32; STACK]) -> usize {
    if STATE.sealed.get() != 0 || c_api::rid_load_effect_depth() != 0 {
        return x4::stack::capture_rvas(0, &mut frames[..]);
    }
    let low = x4::image::address(0).value();
    let high = low + x4::image::IMAGE_SPAN as usize;
    if caller.value() >= low && caller.value() < high {
        frames[0] = x4::image::rva900_of(caller) as u32;
        return 1;
    }
    0
}
