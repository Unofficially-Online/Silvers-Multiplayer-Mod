//! What the own solver keeps. Armed and restored on the UI thread; X4's solver call (the hook) and the replays of
//! step slot 6 run on the MoveWorker, one at a time; the tests write the switches and the stand-ins.
use x4::patch::CodePage;
use x4::{CText, Cell, Flag, OwnTable};

use super::c_api::{RequestFn, SolveFn};
use super::types::{
    Delta, FreeStep, HeldStep, KINDS, NO_FREE, NO_HELD, NO_NOTE, NO_STAT, Note, PAGE, RING, SolverState, Stat,
};

/// The switches (UI thread at arm and restore; the tests write them too).
pub struct Switches {
    /// Armed: the hook acts.
    pub armed: Flag,
    /// The call site holds our displacement.
    pub installed: Flag,
    /// A private call faulted: nothing more is replayed.
    pub failed: Flag,
    /// 'present': the predictor draws with the solver.
    pub draws: Flag,
    /// 'observe': the replays are checked against X4's pose.
    pub checks: Flag,
    /// The player drew without the solver (gate.own_solver_draw(0)).
    pub off: Flag,
}

/// The states and the records (allocated at the first arm, kept for good).
pub struct Records {
    /// The states after X4's call, by tick % RING.
    pub posts: Cell<Option<OwnTable<SolverState, RING>>>,
    /// The state before X4's call (MoveWorker scratch).
    pub pre: Cell<Option<OwnTable<SolverState, 1>>>,
    /// The state the private calls fly (MoveWorker scratch).
    pub work: Cell<Option<OwnTable<SolverState, 1>>>,
    /// What X4 put in between two calls, by tick % RING.
    pub deltas: Cell<Option<OwnTable<Delta, RING>>>,
    /// The steps whose state after X4's call is kept.
    pub notes: Cell<[Note; RING]>,
    /// The controls the predictor held at each step (written by the kept C part's neighbour reads).
    pub held: Cell<[HeldStep; RING]>,
    /// The steps drawn without assist.
    pub free: Cell<[FreeStep; RING]>,
}

/// Counters of the hook and the checks (MoveWorker; the status row reads them on the UI thread).
pub struct Counters {
    /// Solver calls through the stub.
    pub calls: Cell<u64>,
    /// Calls for this client's own ship in an admitted step.
    pub own: Cell<u64>,
    /// A second call in one step (not a step).
    pub again: Cell<u64>,
    /// One-step replays.
    pub one: Cell<u64>,
    /// One-step replays bit for bit equal.
    pub one_exact: Cell<u64>,
    /// Words the one-step replays differed in.
    pub one_words: Cell<u64>,
    /// One-step replays skipped (no state before).
    pub one_skipped: Cell<u64>,
    /// Steps in which X4 moved the pose or the velocity itself.
    pub foreigns: Cell<u64>,
    /// Steps with more words put in than recorded.
    pub overflows: Cell<u64>,
    /// Blocks X4 would not leave (its loop runs on the clock).
    pub bad: Cell<u64>,
    /// Rows written.
    pub frames: Cell<u64>,
    /// Paths given to the predictor.
    pub drawn: Cell<u64>,
    /// Paths of the step before, continued.
    pub continued: Cell<u64>,
    /// Paths laid from another object's space.
    pub laid: Cell<u64>,
    /// Refused: the ship was elsewhere.
    pub apart: Cell<u64>,
    /// Refused: something else pushes the ship.
    pub pushes: Cell<u64>,
    /// Paths drawn without assist.
    pub frees: Cell<u64>,
}

/// The time the work takes, in microseconds.
pub struct Timing {
    /// The latest: the hook's share; real and want; chan and pend; all of slot 6.
    pub us: Cell<[f64; 4]>,
    /// Their sums.
    pub us_sum: Cell<[f64; 4]>,
    /// Their largest.
    pub us_max: Cell<[f64; 4]>,
    /// Steps summed.
    pub us_n: Cell<u64>,
    /// Both paths of a drawn step.
    pub draw_us: Cell<f64>,
    /// Their sum.
    pub draw_sum: Cell<f64>,
    /// Their largest.
    pub draw_max: Cell<f64>,
}

/// The Lua methods' buffers (C's static buffers; UI thread).
pub struct LuaBuffers {
    /// gate.own_solver_delta's text.
    pub delta: Cell<[u8; super::types::DELTAS * 24 + 256]>,
    /// gate.own_solver_dump's text.
    pub dump: Cell<[u8; super::types::PART * 2 + 256]>,
}

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The switches.
    pub switches: Switches,
    /// The stub page X4's call goes through (kept for good once found).
    pub page: Cell<Option<CodePage<PAGE>>>,
    /// Where arming stopped, or what the hook last met.
    pub stage: Cell<CText>,
    /// The states and records.
    pub records: Records,
    /// The scores per kind.
    pub stats: Cell<[Stat; KINDS]>,
    /// The counters.
    pub counters: Counters,
    /// The time taken.
    pub timing: Timing,
    /// The parent object of the step before (a change is a zone change); an address, compared only.
    pub parent: Cell<x4::Address>,
    /// Tests: in place of X4's solver.
    pub test_solve: Cell<Option<SolveFn>>,
    /// Tests: in place of X4's velocity request.
    pub test_request: Cell<Option<RequestFn>>,
    /// The Lua methods' buffers.
    pub lua: LuaBuffers,
}

/// The one instance.
pub static STATE: State = State {
    switches: Switches {
        armed: Flag::new(false),
        installed: Flag::new(false),
        failed: Flag::new(false),
        draws: Flag::new(false),
        checks: Flag::new(false),
        off: Flag::new(false),
    },
    page: Cell::new(None),
    stage: Cell::new(CText::of(c"off")),
    records: Records {
        posts: Cell::new(None),
        pre: Cell::new(None),
        work: Cell::new(None),
        deltas: Cell::new(None),
        notes: Cell::new([NO_NOTE; RING]),
        held: Cell::new([NO_HELD; RING]),
        free: Cell::new([NO_FREE; RING]),
    },
    stats: Cell::new([NO_STAT; KINDS]),
    counters: Counters {
        calls: Cell::new(0),
        own: Cell::new(0),
        again: Cell::new(0),
        one: Cell::new(0),
        one_exact: Cell::new(0),
        one_words: Cell::new(0),
        one_skipped: Cell::new(0),
        foreigns: Cell::new(0),
        overflows: Cell::new(0),
        bad: Cell::new(0),
        frames: Cell::new(0),
        drawn: Cell::new(0),
        continued: Cell::new(0),
        laid: Cell::new(0),
        apart: Cell::new(0),
        pushes: Cell::new(0),
        frees: Cell::new(0),
    },
    timing: Timing {
        us: Cell::new([0.0; 4]),
        us_sum: Cell::new([0.0; 4]),
        us_max: Cell::new([0.0; 4]),
        us_n: Cell::new(0),
        draw_us: Cell::new(0.0),
        draw_sum: Cell::new(0.0),
        draw_max: Cell::new(0.0),
    },
    parent: Cell::new(x4::Address::new(0)),
    test_solve: Cell::new(None),
    test_request: Cell::new(None),
    lua: LuaBuffers {
        delta: Cell::new([0; super::types::DELTAS * 24 + 256]),
        dump: Cell::new([0; super::types::PART * 2 + 256]),
    },
};
