//! What island order keeps. Installed, checked and restored on the UI thread; the counters are written by the
//! threads that solve the islands, through the stub, as C's plain counters (the failures interlocked); the tests
//! replace the owner key and the sort and set the counters.
use x4::{Address, AtomicI64, CText, Cell, Flag};

/// The owners' portable key (C's iorder_owner_key: world_identity_key; the tests set their own).
pub type OwnerKeyFn = extern "C" fn(u64) -> u64;
/// X4's sort of an island's constraint indices (C's iorder_sort_fn): begin, end, the manager.
pub type SortFn = extern "C" fn(*mut u32, *mut u32, *mut core::ffi::c_void);

/// The owner key the module starts with: world_identity_key's answer (C's iorder_owner_key_native).
extern "C" fn owner_key_native(runtime: u64) -> u64 {
    super::c_api::identity_key(runtime)
}

/// Island order's state (one instance, `STATE`).
#[repr(C, align(16))]
pub struct State {
    /// The stub page near the site (allocated once, never freed).
    pub stub: Cell<Address>,
    /// The call is ours.
    pub installed: Flag,
    /// The last restore put X4's call back.
    pub restored: Flag,
    /// The constraints are rekeyed (false: the stub serves the CONSTRAINT trace alone).
    pub rekey: Flag,
    /// What happened last: a stage or the failure's name.
    pub stage: Cell<CText>,
    /// Unreadable constraints and failed checks (the tick check stops the gate on any).
    pub failures: AtomicI64,
    /// Rekeyed sorts.
    pub sorts: Cell<u64>,
    /// Constraints rekeyed.
    pub constraints: Cell<u64>,
    /// Bodies keyed by their BodyID.
    pub unkeyed: Cell<u64>,
    /// Equal neighbouring keys after X4's sort.
    pub ties: Cell<u64>,
    /// Pointer-like words among the hashed bytes (a layout check; 0 expected).
    pub pointerish: Cell<u64>,
    /// Point counts out of range.
    pub badcount: Cell<u64>,
    /// The owner key (the tests set their own).
    pub owner_key: Cell<Option<OwnerKeyFn>>,
    /// The sort called after the rekey (the tests set their own; None: the image's).
    pub original: Cell<Option<SortFn>>,
}

/// The one instance.
pub static STATE: State = State {
    stub: Cell::new(Address::NULL),
    installed: Flag::new(false),
    restored: Flag::new(false),
    rekey: Flag::new(false),
    stage: Cell::new(CText::of(c"idle")),
    failures: AtomicI64::new(0),
    sorts: Cell::new(0),
    constraints: Cell::new(0),
    unkeyed: Cell::new(0),
    ties: Cell::new(0),
    pointerish: Cell::new(0),
    badcount: Cell::new(0),
    owner_key: Cell::new(Some(owner_key_native as OwnerKeyFn)),
    original: Cell::new(None),
};
