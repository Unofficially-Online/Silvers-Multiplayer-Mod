//! The hook and local hold state. The UI thread owns the bounded list of held readers.
use x4::c::Volatile;
use x4::{Address, AtomicI32, AtomicI64, CText, Cell, Flag};

use super::types::{ROWS, SCOPES, StepFn, TEXT_BYTES};

/// The module's state (C's nrw_* / nlh_* statics).
#[repr(C, align(16))]
pub struct State {
    /// The hook on X4's refresh.
    pub hook: Hook,
    /// The hold: on, its counts and its rows.
    pub hold: Hold,
    /// The preview hold: the Linear step's vtable entry.
    pub step: Step,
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
    /// A change to the entry or page stays fatal until shutdown.
    pub failures: AtomicI64,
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

/// The preview hold (UI thread): X4's step the entry held, installed, the calls held and the tick of the last.
#[repr(C)]
pub struct Step {
    /// X4's Linear step, as the entry held it at arming (C's nlh_step_native).
    pub native: Cell<Option<StepFn>>,
    /// 1 while the entry holds our step (C's nlh_step_installed).
    pub installed: Flag,
    /// Calls held (C's nlh_steps_held).
    pub held: Cell<u64>,
    /// The tick of the last held call (C's nlh_step_tick).
    pub tick: Cell<u64>,
}

/// The module's one state.
pub static STATE: State = State {
    hook: Hook {
        installed: Flag::new(false),
        restored: Flag::new(false),
        page: Cell::new(Address::NULL),
        any: AtomicI32::new(0),
        failures: AtomicI64::new(0),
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
    step: Step {
        native: Cell::new(None),
        installed: Flag::new(false),
        held: Cell::new(0),
        tick: Cell::new(0),
    },
};
