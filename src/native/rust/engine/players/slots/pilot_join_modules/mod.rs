//! The R5 entries in pilot_state carry each slot's module state from the join save to the resume.
//! The joiner checks them before it changes seats and restores them after the pilot tables.
//! Both implementations use C's m5 storage, including every byte of padding in the hex text.
mod c_api;
mod modules_apply;
mod modules_check;
mod modules_decode;
mod modules_encode;
mod state;
mod types;

use core::ffi::CStr;

use x4::CText;

/// A refusal names the first failed check in pilot_join's status row.
type Checked = Result<(), &'static CStr>;

/// Publish the reason only on refusal and return the value expected by pilot_join.
fn answer(result: Checked) -> i32 {
    match result {
        Ok(()) => 1,
        Err(why) => {
            c_api::resume_why(CText::of(why));
            0
        }
    }
}

/// The modules whose state must agree on both sides of the join.
fn armed() -> u32 {
    u32::from(c_api::death_armed() != 0)
        | (u32::from(c_api::fire_armed() != 0) << 1)
        | (u32::from(c_api::foot_armed() != 0) << 2)
        | (u32::from(c_api::foot_slots_armed() != 0) << 3)
        | (u32::from(c_api::ui_armed() != 0) << 4)
        | (u32::from(c_api::hits_armed() != 0) << 5)
        | (u32::from(c_api::room_attention() != 0) << 7)
        | (u32::from(c_api::room_first() != 0) << 8)
}
