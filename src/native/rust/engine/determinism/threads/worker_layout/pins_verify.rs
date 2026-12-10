//! X4's code the layout relies on is as pinned, and the X4 objects it reads (C: wlay_pins, wlay_manager).
use x4::data::job_thread_manager::proposed::pin::GET_SUPPORTED_THREAD_COUNT;
use x4::data::path_batch::proposed::function::{CONSTRUCT_LIST, DESTROY_RANGE, VECTOR_RESERVE};
use x4::data::pathing_manager::global::INSTANCE as PATHING_MANAGER;
use x4::data::pathing_manager::proposed::function::ASSIGN_AGENT_TO_BATCH;
use x4::data::pathing_manager::proposed::pin::CONSTRUCT_LAYOUT;
use x4::data::x_job_system::proposed::pin::XJOB_SYSTEM_GET_MAX_CONCURRENCY;
use x4::{Address, image, pin_ok};

/// Every pin in C's order (AssignAgentToBatch, the constructor's layout, the batch list constructor, the
/// reserve, the destroy, Jolt's GetMaxConcurrency, the thread count's clamp); the first mismatch ends it.
pub fn pins_ok() -> bool {
    pin_ok(&ASSIGN_AGENT_TO_BATCH)
        && pin_ok(&CONSTRUCT_LAYOUT)
        && pin_ok(&CONSTRUCT_LIST)
        && pin_ok(&VECTOR_RESERVE)
        && pin_ok(&DESTROY_RANGE)
        && pin_ok(&XJOB_SYSTEM_GET_MAX_CONCURRENCY)
        && pin_ok(&GET_SUPPORTED_THREAD_COUNT)
}

/// X4's pathing manager (a guarded read of its global); None before the image is known or when unreadable or NULL.
pub fn read_manager() -> Option<Address> {
    if image::base().is_null() {
        return None;
    }
    image::read_global::<usize>(&PATHING_MANAGER).map(Address::new).filter(|m| !m.is_null())
}
