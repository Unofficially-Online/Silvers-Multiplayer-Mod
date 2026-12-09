//! The check that X4's code around the hazard check is still the code it was studied in (C: hzc_block_ok,
//! hzc_pins): Player::Move's block from the clock call to the click's re-arm, the constructor's stores, the clock.
use x4::data::player::proposed::pin::{CONSTRUCT_HAZARD_STORES, MOVE_HAZARD_BLOCK};
use x4::data::player::proposed::site::MOVE_HAZARD_CLICK_SOUND_CALL;
use x4::data::player::site::MOVE_POST_ENTERING_ATMOSPHERE_SIGNAL_EVENT_LOAD;
use x4::data::timer::proposed::function::GET_REAL_TIME;
use x4::pin_ok;

use super::state::STATE;
use super::types::{CLICK_BYTES, POST_BYTES};

/// Bytes of the pinned block (C's HZC_BLOCK_SIZE).
const BLOCK_BYTES: usize = MOVE_HAZARD_BLOCK.size as usize;
/// Where pilot_death's post patch sits in the block.
const POST_AT: usize = (MOVE_POST_ENTERING_ATMOSPHERE_SIGNAL_EVENT_LOAD.rva - MOVE_HAZARD_BLOCK.rva) as usize;
/// Where pilot_death's click patch sits in the block.
const CLICK_AT: usize = (MOVE_HAZARD_CLICK_SOUND_CALL.rva - MOVE_HAZARD_BLOCK.rva) as usize;

/// The block holds X4's bytes, reading each of pilot_death's two patches as X4's while it is exactly that patch.
pub fn block_ok() -> bool {
    let patches = &STATE.patches;
    if patches.post_ours.get() == 0 && patches.click_ours.get() == 0 {
        return pin_ok(&MOVE_HAZARD_BLOCK);
    }
    let mut copy = [0u8; BLOCK_BYTES];
    if !x4::image::address(MOVE_HAZARD_BLOCK.rva).read_into(&mut copy) {
        return false;
    }
    let post = &mut copy[POST_AT..POST_AT + POST_BYTES];
    if patches.post_ours.get() != 0 && *post == patches.post_patched.get() {
        post.copy_from_slice(&patches.post_original.get());
    }
    let click = &mut copy[CLICK_AT..CLICK_AT + CLICK_BYTES];
    if patches.click_ours.get() != 0 && *click == patches.click_patched.get() {
        click.copy_from_slice(&patches.click_original.get());
    }
    x4::mem::hash_ok(&copy, MOVE_HAZARD_BLOCK.sha())
}

/// The block, the constructor's deadline stores and X4's real-time clock all hold their studied bytes (C's order).
pub fn pins() -> bool {
    block_ok() && pin_ok(&CONSTRUCT_HAZARD_STORES) && pin_ok(&GET_REAL_TIME)
}
