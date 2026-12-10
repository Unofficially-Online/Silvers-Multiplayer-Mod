//! X4's solver block and its call's arguments copied into a state of ours, every word that points into the block
//! moved to the work state's block (C: osolv_copy, osolv_take).
use x4::Address;

use super::c_api;
use super::state::STATE;
use super::types::{BLOCK_BYTES, SolverState, WORDS};

/// The words of `source(i)` for i below `to.len()` into `to`, each that points into [from, from + the block)
/// moved by `delta` (C's osolv_copy; unsigned wrapping as in C).
pub fn copy_moved(to: &mut [u64], source: impl Fn(usize) -> u64, from: u64, delta: u64) {
    for (i, word) in to.iter_mut().enumerate() {
        let q = source(i);
        *word = q.wrapping_add(if q.wrapping_sub(from) < BLOCK_BYTES as u64 { delta } else { 0 });
    }
}

/// The block X4 calls the solver with and the call's four arguments, into `to` (C's osolv_take; plain reads as
/// C's memcpy of X4's memory).
pub fn take_call(to: &mut SolverState, block: Address, args: &CallArgs) {
    let work = c_api::table_address(STATE.records.work.get().expect("osolv_work"));
    copy_moved(
        &mut to.words[..WORDS],
        |i| block.offset(8 * i).load_plain::<u64>(),
        block.value() as u64,
        (work.value() as u64).wrapping_sub(block.value() as u64),
    );
    to.acceleration = args.acceleration.load_plain::<[u64; 4]>();
    to.local = args.local.load_plain::<[f32; 8]>();
    to.pose = args.pose.load_plain::<[f32; 16]>();
    to.velocity = args.velocity.load_plain::<[f32; 8]>();
}

/// The solver call's arguments after the block (C's acceleration, local, pose, velocity).
#[derive(Clone, Copy)]
pub struct CallArgs {
    /// The acceleration (8 floats).
    pub acceleration: Address,
    /// The local frame (8 floats).
    pub local: Address,
    /// The pose (16 floats).
    pub pose: Address,
    /// The velocity (8 floats).
    pub velocity: Address,
}
