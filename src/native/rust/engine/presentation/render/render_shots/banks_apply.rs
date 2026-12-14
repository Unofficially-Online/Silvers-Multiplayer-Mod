//! Swap private shot blocks for the draw and give back each engine block in reverse order.
use x4::{Address, CText, os};

use super::state::STATE;
use super::types::{ITEMS, RawPose};
use super::{c_api, control_arm, x4_needs};

/// Publish one exact block copy with just the xyz lanes replaced, remembering successful swaps only.
pub fn install(view: Address, engine: Address, pose: &RawPose) -> bool {
    if c_api::swap_count() >= ITEMS {
        c_api::bump_full();
        return false;
    }
    let mine = c_api::block(c_api::swap_count());
    if c_api::copy_block(engine, mine) == 0 {
        return false;
    }
    for (i, row) in pose.chunks_exact(4).enumerate() {
        mine.offset(i * size_of::<[f32; 4]>()).store_plain([row[0], row[1], row[2]]);
    }
    let slot = view.offset(x4_needs::BLOCK);
    let expected = engine.value() as u64;
    if slot.compare_exchange_u64(expected, mine.value() as u64) != expected {
        return false;
    }
    c_api::set_swap_slot(c_api::swap_count(), slot);
    c_api::set_swap_engine(c_api::swap_count(), engine);
    c_api::set_swap_mine(c_api::swap_count(), mine);
    c_api::bump_swap_count();
    true
}

/// A foreign block counts as a failure but does not stop restoration of earlier swaps.
pub fn leave(entered: bool) {
    if !entered {
        return;
    }
    let start = os::performance_counter();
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
    let us = c_api::us(os::performance_counter().wrapping_sub(start));
    STATE.apply.last.set(STATE.apply.last.get().wrapping_add(us));
    STATE.apply.finish();
}
