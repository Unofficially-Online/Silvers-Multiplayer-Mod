//! What the nav local hold keeps, in C's statics' types: the watch (diagnostics/watches/nav_refresh_watch.h),
//! the gate and the tests read and set them by their C names. The hold's counts are the UI thread's; the
//! hook's flags and the watch's counters any thread's (interlocked).
use x4::c::Volatile;
use x4::{Address, AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{ROWS, SCOPES, TEXT_BYTES};

/// The module's state (C's nrw_* / nlh_* / nst_* statics).
#[repr(C, align(16))]
pub struct State {
    /// The hook on X4's refresh.
    pub hook: Hook,
    /// The hold: on, its counts and its rows.
    pub hold: Hold,
    /// The watch's switches, window and counters (the watch arms them).
    pub watch: Watch,
    /// The store counts' and the store owner's switches (the watch arms them).
    pub stores: Stores,
}

/// The hook: installed at arming on the UI thread, restored by the gate thread.
#[repr(C)]
pub struct Hook {
    /// 1 while X4's entry jumps to our stub.
    pub installed: Flag,
    /// 1 once X4's bytes are back.
    pub restored: Flag,
    /// Our page near the entry: the stub, the trampoline (NULL before the first install; never freed).
    pub page: Cell<Address>,
    /// 1 while X4's bytes under the patch are ours (the gate's copy helpers read it on any thread).
    pub any: AtomicI32,
    /// The read selector's word in the running build (set at the install).
    pub selector: Cell<*mut Volatile<u32>>,
    /// The install's or the restore's last word ("idle", "armed", a refusal).
    pub stage: Cell<CText>,
}

/// The hold's state: on, its counts (UI thread only), the rows' (owner, caller) pairs and their text.
#[repr(C)]
pub struct Hold {
    /// 1 while the hold answers (interlocked; the restore clears it first).
    pub on: AtomicI32,
    /// Calls held.
    pub held: Cell<u64>,
    /// Distinct ticks with a held call.
    pub ticks: Cell<u64>,
    /// The tick of the last held call.
    pub tick_last: Cell<u64>,
    /// The tick of the first held call.
    pub first_tick: Cell<u64>,
    /// The owner of the first held call's controller.
    pub first_owner: Cell<u64>,
    /// The owner of the last held call's controller.
    pub last_owner: Cell<u64>,
    /// Calls held by phase (UI, dispatch, present, render, view).
    pub scopes: Cell<[u64; SCOPES]>,
    /// The pairs' owners.
    pub pair_owner: Cell<[u64; ROWS]>,
    /// The pairs' callers (9.00 RVAs).
    pub pair_caller: Cell<[usize; ROWS]>,
    /// Pairs kept.
    pub pairs: Cell<u32>,
    /// The rows the probe logs (gate.nav_local_hold_rows), one a line.
    pub text: Cell<[core::ffi::c_char; TEXT_BYTES]>,
    /// Bytes of `text` in use.
    pub text_used: Cell<usize>,
    /// The arming's last word ("idle", "armed", a refusal, "restored").
    pub stage: Cell<CText>,
}

/// The watch's window and counters (diagnostics/watches/nav_refresh_watch.h arms them).
#[repr(C)]
pub struct Watch {
    /// 1 while the watch's window is armed (the hook may be installed for the hold alone).
    pub watching: AtomicI32,
    /// The window's first tick.
    pub from: Cell<u64>,
    /// The window's last tick (0: no window).
    pub to: Cell<u64>,
    /// Only this owner's calls get rows (0: every owner).
    pub owner_only: Cell<u64>,
    /// Calls of X4's refresh on the UI thread.
    pub calls_ui: AtomicI64,
    /// Calls of X4's refresh on other threads.
    pub calls_other: AtomicI64,
    /// Refreshes on the UI thread.
    pub refresh_ui: AtomicI64,
    /// Refreshes on other threads.
    pub refresh_other: AtomicI64,
    /// Refreshes whose cursor did not end at the selector.
    pub lost: AtomicI64,
    /// Rows appended.
    pub rows: AtomicI64,
    /// Rows that did not fit.
    pub dropped: AtomicI64,
    /// Tick checks that found the site changed.
    pub failures: AtomicI64,
}

/// The store counts' and the store owner's switches.
#[repr(C)]
pub struct Stores {
    /// 1 while the store counts count.
    pub counting: AtomicI32,
    /// 1 while only the walk's thread may refresh.
    pub owner_on: AtomicI32,
}

/// The module's one state.
pub static STATE: State = State {
    hook: Hook {
        installed: Flag::new(false),
        restored: Flag::new(false),
        page: Cell::new(Address::NULL),
        any: AtomicI32::new(0),
        selector: Cell::new(core::ptr::null_mut()),
        stage: Cell::new(CText::of(c"idle")),
    },
    hold: Hold {
        on: AtomicI32::new(0),
        held: Cell::new(0),
        ticks: Cell::new(0),
        tick_last: Cell::new(0),
        first_tick: Cell::new(0),
        first_owner: Cell::new(0),
        last_owner: Cell::new(0),
        scopes: Cell::new([0; SCOPES]),
        pair_owner: Cell::new([0; ROWS]),
        pair_caller: Cell::new([0; ROWS]),
        pairs: Cell::new(0),
        text: Cell::new([0; TEXT_BYTES]),
        text_used: Cell::new(0),
        stage: Cell::new(CText::of(c"idle")),
    },
    watch: Watch {
        watching: AtomicI32::new(0),
        from: Cell::new(0),
        to: Cell::new(0),
        owner_only: Cell::new(0),
        calls_ui: AtomicI64::new(0),
        calls_other: AtomicI64::new(0),
        refresh_ui: AtomicI64::new(0),
        refresh_other: AtomicI64::new(0),
        lost: AtomicI64::new(0),
        rows: AtomicI64::new(0),
        dropped: AtomicI64::new(0),
        failures: AtomicI64::new(0),
    },
    stores: Stores { counting: AtomicI32::new(0), owner_on: AtomicI32::new(0) },
};
