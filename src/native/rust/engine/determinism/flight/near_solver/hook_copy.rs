//! X4's solver call through our stub, on X4's pathing workers: X4's call first, then the block and the call's four
//! arguments copied into the ship's state of this step (C: nsolv_find, nsolv_original, nsolv_hook).
use core::ffi::c_void;

use x4::Ordering::SeqCst;

use super::super::own_solver::{WORDS, copy_moved, now_us};
use super::c_api::{self, SolveFn};
use super::state::STATE;
use super::types::Ship;

/// The place of `block`: its own, else the first free one it claims (compare-and-swap); the first place is kept
/// for the own ship unless there is only one (C's nsolv_find).
pub fn find(block: u64) -> Option<&'static Ship> {
    let count = STATE.count.get() as usize;
    let places = || STATE.ships.iter().take(count);
    if let Some(s) = places().find(|s| s.block.load(SeqCst) == block) {
        return Some(s);
    }
    let first = usize::from(count > 1 && block != STATE.own.get().value() as u64);
    places()
        .skip(first)
        .find(|s| s.block.load(SeqCst) == 0 && s.block.compare_exchange(0, block, SeqCst, SeqCst).is_ok())
}

/// X4's solver, or the tests' stand-in (C's nsolv_original).
pub fn original() -> SolveFn {
    STATE.test_solve.get().unwrap_or_else(c_api::x4_solver)
}

/// The stub's call: X4's answer, after the block of a placed ship was copied into its state of this step; a
/// second call in one step only counts (C's nsolv_hook).
pub fn hook(
    block: *mut c_void,
    acceleration: *mut c_void,
    local: *mut c_void,
    pose: *mut c_void,
    velocity: *mut c_void,
) -> u64 {
    let result = original()(block, acceleration, local, pose, velocity);
    let tick = c_api::issued_tick();
    if !STATE.armed.is_set() || STATE.failed.load(SeqCst) != 0 || c_api::session_active() == 0 || tick == 0 {
        return result;
    }
    let Some(s) = find(block as u64) else {
        return result;
    };
    let t = now_us();
    let half = (tick & 1) as usize;
    if s.tick[half].swap(0, SeqCst) == tick as i64 {
        STATE.counters.twice.fetch_add(1, SeqCst);
        return result;
    }
    let to = c_api::state_at(s.states.get(), half);
    let from = block as u64;
    let delta = (c_api::work_address().value() as u64).wrapping_sub(from);
    copy_moved(&mut to.words[..WORDS], |i| c_api::word_at(block, i), from, delta);
    c_api::copy_args(to, acceleration, local, pose, velocity);
    s.tick[half].swap(tick as i64, SeqCst);
    STATE.counters.copy_ns.fetch_add(x4::float::to_i64_c(1e3 * (now_us() - t)), SeqCst);
    STATE.counters.copies.fetch_add(1, SeqCst);
    result
}
