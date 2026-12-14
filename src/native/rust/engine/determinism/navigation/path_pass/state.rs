//! What path pass keeps (C's ppass_* variables). Arming and restore on the UI thread; the pass's counters on the
//! pathing thread; `wrong` by every thread of the pass (interlocked); `any` by the gate's patch view on any thread.
//! ppass_manager and the tail timings stay C's (path_parallel/state.h: path_parallel writes them): c_api.rs.
use core::ffi::c_void;

use x4::patch::CodePage;
use x4::{AtomicI32, CText, Cell, Flag};

use super::types::{CALL_BYTES, EVENTS, Event, PAGE_BYTES, PairFn, PassFn};

/// Path pass's state.
#[repr(C, align(16))]
pub struct State {
    /// 1 own passes, 2 'check' (UI thread at arming).
    pub mode: Cell<i32>,
    /// The call is ours.
    pub installed: Flag,
    /// The last restore put X4's call back.
    pub restored: Flag,
    /// 'check' until this step, then own if nothing differed (0: never; native_gate_path_pass_from_test).
    pub from: Cell<u64>,
    /// The page whose jump the call reaches, found at the first arming, never freed.
    pub page: Cell<Option<CodePage<PAGE_BYTES>>>,
    /// The call's bytes as X4 has them.
    pub original: Cell<[u8; CALL_BYTES]>,
    /// Our call: of the page's jump.
    pub patched: Cell<[u8; CALL_BYTES]>,
    /// The call may hold ours: the gate's patch view is on (interlocked).
    pub any: AtomicI32,
    /// What happened last.
    pub stage: Cell<CText>,
    /// This pass: agents in the wrong sort of batch (interlocked, every thread of the pass).
    pub wrong: AtomicI32,
    /// The pass's game time, the events' time (pathing thread).
    pub time: Cell<f64>,
    /// The pathing thread's pass counters.
    pub counts: Counts,
    /// The key stage's events in the map's order (pathing thread; C's function-static table).
    pub events: Cell<[Event; EVENTS]>,
    /// What the C tests replace (all empty in the game).
    pub tests: TestHooks,
}

/// The pathing thread's counters, as the PATH_PASS row shows them.
#[repr(C)]
pub struct Counts {
    /// Passes done here.
    pub own: Cell<u64>,
    /// Passes given to X4: an agent in the wrong sort of batch.
    pub moved: Cell<u64>,
    /// Passes given to X4: the batches' members are not the map's size.
    pub sizes: Cell<u64>,
    /// Passes given to X4: a new temporary zone waits.
    pub slot: Cell<u64>,
    /// Passes given to X4: path_parallel's walk refused.
    pub walk: Cell<u64>,
    /// Passes given to X4: outside a session's frames.
    pub outside: Cell<u64>,
    /// Events moved into the command queue.
    pub events_sum: Cell<u64>,
    /// New agents dealt into batches.
    pub new: Cell<u64>,
    /// The walks' time of own passes, in microseconds.
    pub sum_head_us: Cell<u64>,
    /// 'check': agents compared.
    pub checks: Cell<u64>,
    /// 'check': the map and the pass's tasks differ.
    pub check_set: Cell<u64>,
    /// 'check': a runtime ID differs.
    pub check_key: Cell<u64>,
    /// 'check': a path point count differs.
    pub check_tail: Cell<u64>,
}

/// What the C tests replace: X4's functions and the write bank.
#[repr(C)]
pub struct TestHooks {
    /// Replaces X4's per-agent sync.
    pub agent: Cell<Option<PairFn>>,
    /// Replaces X4's RunPass.
    pub run_pass: Cell<Option<PassFn>>,
    /// Replaces X4's AssignAgentToBatch.
    pub assign: Cell<Option<PairFn>>,
    /// Replaces X4's list clear.
    pub clear: Cell<Option<extern "C" fn(*mut c_void)>>,
    /// Replaces X4's write bank index.
    pub bank: Cell<*mut u32>,
}

/// The one state.
pub static STATE: State = State {
    mode: Cell::new(0),
    installed: Flag::new(false),
    restored: Flag::new(false),
    from: Cell::new(0),
    page: Cell::new(None),
    original: Cell::new([0; CALL_BYTES]),
    patched: Cell::new([0; CALL_BYTES]),
    any: AtomicI32::new(0),
    stage: Cell::new(CText::of(c"idle")),
    wrong: AtomicI32::new(0),
    time: Cell::new(0.0),
    counts: Counts {
        own: Cell::new(0),
        moved: Cell::new(0),
        sizes: Cell::new(0),
        slot: Cell::new(0),
        walk: Cell::new(0),
        outside: Cell::new(0),
        events_sum: Cell::new(0),
        new: Cell::new(0),
        sum_head_us: Cell::new(0),
        checks: Cell::new(0),
        check_set: Cell::new(0),
        check_key: Cell::new(0),
        check_tail: Cell::new(0),
    },
    events: Cell::new([Event { key: 0, task: 0, pad: 0 }; EVENTS]),
    tests: TestHooks {
        agent: Cell::new(None),
        run_pass: Cell::new(None),
        assign: Cell::new(None),
        clear: Cell::new(None),
        bank: Cell::new(core::ptr::null_mut()),
    },
};

/// Record what happened last.
pub fn stage_set(stage: &'static core::ffi::CStr) {
    STATE.stage.set(CText::of(stage));
}
