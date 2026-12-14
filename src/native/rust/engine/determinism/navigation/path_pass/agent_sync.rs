//! Step 2 on every thread of the pass: X4's per-agent sync for each agent with a list of its own, at the pass's game
//! time, and the batch test (C: ppass_kind3, ppass_agent, ppass_stage_enter, ppass_stage_leave).
use core::ffi::c_void;
use core::mem::offset_of;

use x4::data::{navigation_agent, thread, thread_state};
use x4::{Address, Ordering, image};

use super::c_api;
use super::state::STATE;
use super::types::{InitFn, Job, KIND3, KindFn, MODEL, MODEL_KIND_SLOT, PairFn, TASK_LIST, Task};

/// The agent's flight model is of kind 3 (its vtable's kind slot answers 3); false without a model.
fn is_kind3(agent: Address) -> bool {
    let model = agent.offset(MODEL).load_plain::<usize>();
    if model == 0 {
        return false;
    }
    let model = Address::new(model);
    let vtable = Address::new(model.load_plain::<usize>());
    let kind = Address::new(vtable.offset(MODEL_KIND_SLOT).load_plain::<usize>()).as_c_fn::<KindFn>();
    kind.is_some_and(|kind| kind(model.as_c().cast()) == KIND3)
}

/// Task `task`'s agent: counted when its batch is not of its kind, then X4's sync (or the test's) into its list.
pub fn agent(task: Address) {
    let agent = Address::new(task.offset(offset_of!(Task, agent)).load_plain::<usize>());
    let batch = task.offset(offset_of!(Task, batch)).load_plain::<u16>();
    let third = c_api::job_at(u32::from(batch)).offset(offset_of!(Job, third)).load_plain::<u8>();
    if is_kind3(agent) != (third != 0) {
        STATE.wrong.fetch_add(1, Ordering::SeqCst);
    }
    let sync = STATE
        .tests
        .agent
        .get()
        .unwrap_or_else(|| navigation_agent::function::QUEUE_WAYPOINT_EVENTS.as_c_fn::<PairFn>());
    sync(agent.as_c().cast::<c_void>(), task.offset(TASK_LIST).as_c().cast::<c_void>());
}

/// The calling thread's game time made the pass's (X4's thread block set up first: a thread X4 never set up would do
/// it inside the sync and lose the time); the time it had into `saved`. False: no thread block.
pub fn stage_enter(saved: Address) -> bool {
    let tls = c_api::tls_here();
    if tls.is_null() {
        return false;
    }
    if !c_api::tls_overridden()
        && tls.offset(thread_state::INITIALIZED).load_plain::<u8>() == 0
        && let Some(init) = image::address(thread::rva::STATE_INIT).as_c_fn::<InitFn>()
    {
        init();
    }
    let time = tls.offset(thread_state::GAME_TIME);
    saved.store_plain::<u64>(time.load_plain::<u64>());
    time.store_plain::<f64>(STATE.time.get());
    true
}

/// The calling thread's game time back to `saved`.
pub fn stage_leave(saved: u64) {
    let tls = c_api::tls_here();
    if !tls.is_null() {
        tls.offset(thread_state::GAME_TIME).store_plain::<u64>(saved);
    }
}
