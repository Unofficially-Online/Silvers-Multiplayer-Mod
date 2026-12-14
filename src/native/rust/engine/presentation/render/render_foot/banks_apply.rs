//! Revalidate sampled blocks, replace only their xyz lanes and restore the slots in reverse order.
use x4::{Address, CText};

use super::types::{Item, RawPose};
use super::{c_api, control_arm, x4_needs};

/// Require the same live ID, block and pose bytes before computing a displayed position.
pub fn current(view: Address, item: &Item) -> Option<Address> {
    if c_api::live(item.id.get()) != item.object.get() {
        return None;
    }
    let block = c_api::pointer(view.offset(x4_needs::BLOCK))?;
    if block != item.block.get() {
        return None;
    }
    let pose = c_api::sample_pose(block)?;
    (pose.map(f32::to_bits) == item.pose.get().map(f32::to_bits)).then_some(block)
}

/// Record a swap only after the private copy has replaced the original block.
pub fn install(view: Address, block: Address, pose: &RawPose) -> bool {
    let mine = c_api::block(c_api::swap_count());
    if c_api::copy_block(block, mine) == 0 {
        return false;
    }
    for (i, row) in pose.chunks_exact(4).enumerate() {
        mine.offset(i * size_of::<[f32; 4]>()).store_plain([row[0], row[1], row[2]]);
    }
    let slot = view.offset(x4_needs::BLOCK);
    let expected = block.value() as u64;
    if slot.compare_exchange_u64(expected, mine.value() as u64) != expected {
        return false;
    }
    c_api::set_swap_slot(c_api::swap_count(), slot);
    c_api::set_swap_engine(c_api::swap_count(), block);
    c_api::set_swap_mine(c_api::swap_count(), mine);
    c_api::bump_swap_count();
    true
}

/// Try every restoration even if a foreign slot has already failed the layer.
pub fn leave(entered: bool) {
    if !entered {
        return;
    }
    for i in (0..c_api::swap_count()).rev() {
        let mine = c_api::swap_mine(i).value() as u64;
        let engine = c_api::swap_engine(i).value() as u64;
        if c_api::swap_slot(i).compare_exchange_u64(mine, engine) != c_api::swap_mine(i).value() as u64 {
            c_api::bump_foreign();
            control_arm::fail(CText::of(c"block_foreign"));
        } else {
            c_api::bump_restores();
        }
    }
    c_api::clear_swaps();
    c_api::set_open(0);
}
