//! What the near solver keeps. Armed and restored on the UI thread; X4's pathing workers copy blocks through the
//! hook (Interlocked words); our thread flies the copies; the UI thread writes the rows at step slot 6.
use x4::patch::CodePage;
use x4::thread::Handle;
use x4::{Address, AtomicI32, AtomicI64, CText, Cell, Flag, OwnTable};

use super::super::own_solver::SolverState;
use super::super::own_solver::c_api::SolveFn;
use super::types::{PAGE, SHIPS, STATES, Ship};

/// The counters of the hook (Interlocked).
pub struct Counters {
    /// The step our thread flies next (C's nsolv_tick).
    pub tick: AtomicI64,
    /// Blocks copied.
    pub copies: AtomicI64,
    /// Second calls of a ship in one step.
    pub twice: AtomicI64,
    /// Copies written over while our thread flew them.
    pub late: AtomicI64,
    /// Nanoseconds the copies took.
    pub copy_ns: AtomicI64,
}

/// Our thread's: the floating-point control word it runs with, its time per step, the ships it flew.
pub struct Thread {
    /// The thread (C's HANDLE; None = NULL).
    pub handle: Cell<Option<Handle>>,
    /// Its auto-reset event, set at the end of a step.
    pub event: Cell<Option<Handle>>,
    /// The UI thread's MXCSR at arm.
    pub csr: Cell<u32>,
    /// Microseconds of the last step.
    pub us: Cell<f64>,
    /// Their sum.
    pub us_sum: Cell<f64>,
    /// Their largest.
    pub us_max: Cell<f64>,
    /// Steps flown.
    pub us_n: Cell<u64>,
    /// Ships flown.
    pub flown: Cell<u64>,
}

/// The near solver's state (C's nsolv_* variables).
#[repr(C, align(16))]
pub struct State {
    /// The places.
    pub ships: [Ship; SHIPS],
    /// Places in use (UI thread at arm).
    pub count: Cell<u32>,
    /// Armed: the hook copies.
    pub armed: Flag,
    /// The call site holds our displacement.
    pub installed: Flag,
    /// Our thread stops (Interlocked).
    pub stop: AtomicI32,
    /// A private solver call faulted: nothing more is flown (Interlocked).
    pub failed: AtomicI32,
    /// Where arming stopped, or the state.
    pub stage: Cell<CText>,
    /// The stub page near the call site.
    pub page: Cell<Option<CodePage<PAGE>>>,
    /// The work state, then the ships' states (C's nsolv_work).
    pub work: Cell<Option<OwnTable<SolverState, STATES>>>,
    /// The hook's counters.
    pub counters: Counters,
    /// Our thread.
    pub thread: Thread,
    /// The tests' stand-in for X4's solver.
    pub test_solve: Cell<Option<SolveFn>>,
    /// The own ship's block, whose place is the first (UI thread writes, workers read).
    pub own: Cell<Address>,
}

/// The one state.
pub static STATE: State = State {
    ships: [const { Ship::free() }; SHIPS],
    count: Cell::new(0),
    armed: Flag::new(false),
    installed: Flag::new(false),
    stop: AtomicI32::new(0),
    failed: AtomicI32::new(0),
    stage: Cell::new(CText::of(c"off")),
    page: Cell::new(None),
    work: Cell::new(None),
    counters: Counters {
        tick: AtomicI64::new(0),
        copies: AtomicI64::new(0),
        twice: AtomicI64::new(0),
        late: AtomicI64::new(0),
        copy_ns: AtomicI64::new(0),
    },
    thread: Thread {
        handle: Cell::new(None),
        event: Cell::new(None),
        csr: Cell::new(0),
        us: Cell::new(0.0),
        us_sum: Cell::new(0.0),
        us_max: Cell::new(0.0),
        us_n: Cell::new(0),
        flown: Cell::new(0),
    },
    test_solve: Cell::new(None),
    own: Cell::new(Address::NULL),
};
