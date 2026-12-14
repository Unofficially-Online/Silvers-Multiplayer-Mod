//! The view-cache bank this thread reads: the MoveWorker has its own (C's rwalk_bank).
use x4::data::{component, thread_state};
use x4::{image, tls};

use super::state::STATE;
use super::types::BANK_SHIFT;

/// The byte offset of this thread's view-cache bank in a component's view fields (the tests' bank when set).
pub fn bank_read() -> usize {
    let test = STATE.bank_test.get();
    if test >= 0 {
        return (test as usize) << BANK_SHIFT;
    }
    // C reads the thread's X4 block without a check: a thread without one faults there (here: a panic).
    let mover = tls::block_load::<u32>(thread_state::VIEW_SELECTOR).expect("X4 thread block");
    let index = if mover != 0 {
        &component::global::VIEW_CACHE_LATEST_INDEX
    } else {
        &component::global::VIEW_CACHE_INDEX
    };
    (image::load_value::<u32>(index) as usize) << BANK_SHIFT
}
