//! Path budget's own numbers and the X4 places it rewrites (the macros of path_budget/types.h, compared with C in
//! c_api.rs's constants).
use x4::Address;
use x4::data::pathing_manager::proposed::pin::UPDATE_BATCH_CLOCK_BLOCK_WHOLE;
use x4::data::pathing_manager::proposed::site::UPDATE_BATCH_TURN_CHEAP;
use x4::data::pathing_manager::site::UPDATE_BATCH_NEXT_AGENT;
use x4::image::{address, rva};

/// The gate's stop reason on a changed block or a failed restore (PBUD_STOP_REASON).
pub const STOP_REASON: u32 = 176;
/// The most full updates per batch and pass one may ask for (PBUD_MAX).
pub const MAX: u32 = 100_000;
/// The bytes of the clock block, all rewritten (PBUD_SIZE).
pub const SIZE: usize = UPDATE_BATCH_CLOCK_BLOCK_WHOLE.size as usize;
/// The tries of one switch before it gives up busy (C's literal 200).
pub const SWITCH_ATTEMPTS: u32 = 200;

/// The clock block's first byte in the running image (C's `X4P(PBUD_BLOCK)`).
pub fn block_at() -> Address {
    address(UPDATE_BATCH_CLOCK_BLOCK_WHOLE.rva)
}

/// The distance from the block to `target` in the running build, cut to 32 bits (C's `X4D(target, PBUD_BLOCK)`).
fn distance_from_block(target: u32) -> i32 {
    (rva(target) as i64).wrapping_sub(rva(UPDATE_BATCH_CLOCK_BLOCK_WHOLE.rva) as i64) as i32
}

/// The distance from the block to UpdateBatch's step to the next agent (the stay-full exit).
pub fn to_next_agent() -> i32 {
    distance_from_block(UPDATE_BATCH_NEXT_AGENT.rva)
}

/// The distance from the block to its exit that turns the rest of the batch cheap.
pub fn to_turn_cheap() -> i32 {
    distance_from_block(UPDATE_BATCH_TURN_CHEAP.rva)
}
