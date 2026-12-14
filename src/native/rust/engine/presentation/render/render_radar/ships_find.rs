//! Find the displaced ship whose simulated and drawn poses the radar camera needs.
use x4::Address;

use super::types::{Displaced, PILOT_SLOTS};
use super::{c_api, x4_needs};

/// A matching runtime ID owns the answer, even when its saved or drawn block is no longer usable.
fn poses(object: Address, simulated: Address, drawn: impl FnOnce() -> Address) -> Option<Displaced> {
    let simulated = c_api::sample_pose(simulated)?;
    let drawn = drawn().load_plain();
    (c_api::finite(&drawn) && c_api::finite(&simulated)).then_some(Displaced { object, drawn, simulated })
}

/// Search prediction swaps before the other display swaps, verifying the live block before either pose.
pub fn displaced(id: u64, bank: u32) -> Option<Displaced> {
    let mut j = 0;
    while c_api::prediction_open() != 0 && j < PILOT_SLOTS {
        let object = c_api::prediction_object(j);
        if !c_api::prediction_slot(j).is_null()
            && !object.is_null()
            && c_api::word(object.offset(x4_needs::ID)) == Some(id)
        {
            if c_api::pointer(c_api::prediction_slot(j))? != c_api::prediction_block(j) {
                return None;
            }
            return poses(object, c_api::prediction_saved(j), || c_api::prediction_block(j));
        }
        j += 1;
    }
    let mut i = 0;
    while c_api::display_open() != 0 && bank == c_api::display_bank() && i < c_api::swap_count() {
        let object = x4_needs::component_of(c_api::swap_slot(i), bank);
        if c_api::word(object.offset(x4_needs::ID)) == Some(id) {
            if c_api::pointer(c_api::swap_slot(i))? != c_api::swap_mine(i) {
                return None;
            }
            return poses(object, c_api::swap_engine(i), || c_api::swap_mine(i));
        }
        i += 1;
    }
    None
}
