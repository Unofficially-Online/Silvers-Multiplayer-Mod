//! What path stamp keeps. The mode, limit and stage are set at arming (UI thread); everything else is the
//! MoveWorker's (path_release). Two statics: the small state, and the controller tables kept all zero (.bss).
use x4::{Address, AtomicI32, CText, Cell, Flag};

use super::stamps_write::Refresh;
use super::types::{CAPACITY, LIMIT_DEFAULT};

/// The switches: set at arming on the UI thread, read on MoveWorker.
pub struct Switches {
    /// 0 off, 1 on, 2 check: Interlocked.
    pub mode: AtomicI32,
    /// The waypoint time's limit RefreshFromPathingState compares with (the running build's, read at arming).
    pub limit: Cell<f64>,
    /// Where arming or the last step stopped (a static text).
    pub stage: Cell<CText>,
}

/// One step's state (MoveWorker).
pub struct Step {
    /// The list is made (path_det's counters moved: a dropped list puts them back).
    pub listed: Flag,
    /// The plain stamps are made and the rest is owed.
    pub open: Flag,
    /// 'check': the kinds are recorded and the whole walk compares.
    pub recorded: Flag,
    /// Controllers in the list.
    pub count: Cell<u32>,
    /// Controllers the list skipped.
    pub skipped: Cell<u64>,
    /// path_det's unmapped count before the list.
    pub unmapped_before: Cell<u64>,
    /// path_det's created count before the list.
    pub created_before: Cell<u64>,
    /// The step's game time.
    pub now: Cell<f64>,
    /// The step's read bank.
    pub bank: Cell<u32>,
    /// Controllers queued for X4's refresh.
    pub late_count: Cell<u32>,
    /// 'check': the next listed controller the whole walk should reach.
    pub check_at: Cell<u32>,
    /// 'check': the walk hash when the kinds were recorded.
    pub check_walk: Cell<u64>,
    /// 'check': X4's refresh the comparing refresh calls.
    pub check_original: Cell<Refresh>,
}

/// The counters of the PATH_STAMP row (MoveWorker).
pub struct Counts {
    /// Steps stamped (or checked).
    pub steps: Cell<u64>,
    /// Lists made whole.
    pub lists: Cell<u64>,
    /// Passes over before any batch was laid out.
    pub inline: Cell<u64>,
    /// Steps a hold or a missing thread block kept whole.
    pub held: Cell<u64>,
    /// Lists made again because the identities moved.
    pub remade: Cell<u64>,
    /// Plain stamps made.
    pub plain_sum: Cell<u64>,
    /// Controllers left to X4's refresh.
    pub late_sum: Cell<u64>,
    /// The most controllers left to X4's refresh in one step.
    pub late_max: Cell<u32>,
    /// X4's refresh stored other than expected.
    pub unexpected: Cell<u64>,
    /// 'check': controllers compared.
    pub checks: Cell<u64>,
    /// 'check': a controller not at its listed place, or a walk that differed.
    pub check_list: Cell<u64>,
    /// 'check': a kind that differed.
    pub check_kind: Cell<u64>,
    /// 'check': X4's refresh stored what the plain stamp would not.
    pub check_store: Cell<u64>,
}

/// The parts' times of the last step and their sums, in microseconds (MoveWorker).
pub struct Timings {
    /// The list.
    pub list_us: Cell<u64>,
    /// The plain stamps.
    pub plain_us: Cell<u64>,
    /// X4's refresh for the rest.
    pub late_us: Cell<u64>,
    /// Sum of list_us.
    pub sum_list_us: Cell<u64>,
    /// Sum of plain_us.
    pub sum_plain_us: Cell<u64>,
    /// Sum of late_us.
    pub sum_late_us: Cell<u64>,
}

/// The small state.
#[repr(C, align(16))]
pub struct State {
    /// Hash and list access mode selected before the first plain pass.
    pub direct: Cell<u32>,
    /// Old C boundary calls avoided or shadowed.
    pub candidates: Cell<u64>,
    /// Differences in the handover list or either hash.
    pub mismatches: Cell<u64>,
    /// The switches.
    pub switches: Switches,
    /// One step's state.
    pub step: Step,
    /// The counters.
    pub counts: Counts,
    /// The times.
    pub timings: Timings,
}

/// The controller tables (MoveWorker), all zero at the start.
#[repr(C, align(16))]
pub struct Tables {
    /// The controllers left to X4's refresh, in the walk's order.
    pub late: Cell<[Address; CAPACITY]>,
    /// 'check': each listed controller's kind.
    pub kinds: Cell<[u8; CAPACITY]>,
    /// 'check': each listed controller.
    pub seen: Cell<[Address; CAPACITY]>,
}

/// The module's state.
pub static STATE: State = State {
    direct: Cell::new(0),
    candidates: Cell::new(0),
    mismatches: Cell::new(0),
    switches: Switches {
        mode: AtomicI32::new(0),
        limit: Cell::new(LIMIT_DEFAULT),
        stage: Cell::new(CText::of(c"idle")),
    },
    step: Step {
        listed: Flag::new(false),
        open: Flag::new(false),
        recorded: Flag::new(false),
        count: Cell::new(0),
        skipped: Cell::new(0),
        unmapped_before: Cell::new(0),
        created_before: Cell::new(0),
        now: Cell::new(0.0),
        bank: Cell::new(0),
        late_count: Cell::new(0),
        check_at: Cell::new(0),
        check_walk: Cell::new(0),
        check_original: Cell::new(None),
    },
    counts: Counts {
        steps: Cell::new(0),
        lists: Cell::new(0),
        inline: Cell::new(0),
        held: Cell::new(0),
        remade: Cell::new(0),
        plain_sum: Cell::new(0),
        late_sum: Cell::new(0),
        late_max: Cell::new(0),
        unexpected: Cell::new(0),
        checks: Cell::new(0),
        check_list: Cell::new(0),
        check_kind: Cell::new(0),
        check_store: Cell::new(0),
    },
    timings: Timings {
        list_us: Cell::new(0),
        plain_us: Cell::new(0),
        late_us: Cell::new(0),
        sum_list_us: Cell::new(0),
        sum_plain_us: Cell::new(0),
        sum_late_us: Cell::new(0),
    },
};

/// The controller tables.
pub static TABLES: Tables = Tables {
    late: Cell::new([Address::NULL; CAPACITY]),
    kinds: Cell::new([0; CAPACITY]),
    seen: Cell::new([Address::NULL; CAPACITY]),
};

/// Set the stage text (C: pstamp_stage = "...").
pub fn stage(text: &'static core::ffi::CStr) {
    STATE.switches.stage.set(CText::of(text));
}
