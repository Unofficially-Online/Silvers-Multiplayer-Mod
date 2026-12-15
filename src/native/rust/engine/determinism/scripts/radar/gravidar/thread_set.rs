//! The idle radar thread made ready for a gated pass: its random word keyed and its game time synced as X4's
//! SyncThreadGameTime does (C's gravidar_thread_prepare).
use x4::data::{thread, thread_state, timer, timer_base};
use x4::sync::X4Lock;
use x4::{Address, Ordering, gate, image};

use super::c_api;
use super::state::STATE;
use super::types::FRAME_DOMAIN;

/// One more clock failure (C's InterlockedIncrement64(&gravidar_time_failures)).
fn time_failure_count() {
    STATE.thread.time_failures.fetch_add(1, Ordering::SeqCst);
}

/// The idle radar thread's word keyed and its clock synced for the pass; false when its TLS block is not
/// found or X4's clock went back (C's gravidar_thread_prepare).
pub fn thread_prepare() -> bool {
    let thread = &STATE.thread;
    if (thread.key_all.load(Ordering::Relaxed) != 0 || thread.time_sync.load(Ordering::Relaxed) != 0)
        && thread.slot.get().is_null()
    {
        thread.slot.set(c_api::find_slot());
        if thread.slot.get().is_null() {
            time_failure_count();
            return false;
        }
        if thread.rng.get().is_null() {
            thread.rng.set(thread.slot.get().offset(thread_state::RNG_STATE));
        }
    }
    if thread.key_all.load(Ordering::Relaxed) != 0 && !thread.rng.get().is_null() {
        thread.rng.get().store_plain::<u64>(c_api::lockstep_seed(FRAME_DOMAIN, gate::tick(), 0, 0, 0, 0));
    }
    if thread.time_sync.load(Ordering::Relaxed) != 0 {
        let lock = X4Lock::at(image::address(timer_base::global::LOCK.rva));
        let now = lock.plain(|| image::load_value::<f64>(&timer::global::GAME_TIME));
        let slot: Address = thread.slot.get();
        let before_bits = slot.offset(thread_state::GAME_TIME).load_plain::<u64>();
        let mut before = f64::from_bits(before_bits);
        if now.is_finite()
            && now < before
            && first_sync(thread.again_reused.get(), thread.time_syncs.get(), thread.time_again.get())
        {
            before = 0.0;
            thread.time_again.bump();
        }
        if !now.is_finite() || now < before {
            time_failure_count();
            return false;
        }
        if before != now {
            thread.time_stale.bump();
        }
        slot.offset(thread::GAME_TIME_PREVIOUS).store_plain::<u64>(before.to_bits());
        slot.offset(thread_state::GAME_TIME).store_plain::<u64>(now.to_bits());
        thread.time_syncs.bump();
    }
    true
}

/// Only the first sync of a reused thread can carry over the previous world's later time.
fn first_sync(reused: i32, syncs: u64, resets: u64) -> bool {
    reused != 0 && syncs == 0 && resets == 0
}

/// Only the first sync of a reused session may reset its clock.
#[test]
fn reset_once_per_reuse() {
    assert!(first_sync(1, 0, 0));
    assert!(!first_sync(0, 0, 0));
    assert!(!first_sync(1, 1, 0));
    assert!(!first_sync(1, 0, 1));
}
