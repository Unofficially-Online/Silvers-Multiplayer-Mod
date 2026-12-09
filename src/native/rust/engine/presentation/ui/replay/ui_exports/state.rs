//! What UI exports keeps: the install and the marks (the UI thread at the arming, the marks and the stop), the
//! redirected entries (written at the arming and the stop; the common handler reads the originals), the captured
//! calls (the UI thread: capture and take both run there) and the census (any thread, interlocked). Our page's
//! code is written by the kept C (ui_exports/c_kept.h).
use core::ffi::c_char;

use x4::c::Opaque;
use x4::state::CText;
use x4::{Address, AtomicI32, AtomicI64, Cell};

use super::c_api::PortableFn;
use super::types::{Capture, KINDS, MAX, NO_CAPTURE, NO_ROW, QUEUE, RING, RowCells};

/// The state of the module (one static; every field a cell).
#[repr(C, align(16))]
pub struct State {
    /// 1 while the table's entries hold our stubs (ux_installed; the UI thread).
    pub installed: Cell<i32>,
    /// 1 once the stop gave X4 its entries back (ux_restored).
    pub restored: Cell<i32>,
    /// MODE_OFF, MODE_OBSERVE or MODE_BLOCK (ux_mode; set before the arming's state check).
    pub mode: Cell<i32>,
    /// Per hooked export: 1 when 'block' refuses it (ux_block).
    pub block: Cell<[u8; MAX]>,
    /// Calls refused (ux_blocked; interlocked).
    pub blocked: AtomicI64,
    /// Relayed calls queued for the probe (ux_captured; interlocked).
    pub captured: AtomicI64,
    /// Relayed calls dropped: an object without a portable key (ux_unportable; interlocked).
    pub unportable: AtomicI64,
    /// Relayed calls dropped: a string or record too long (ux_too_long; interlocked).
    pub too_long: AtomicI64,
    /// Relayed calls dropped: the queue full (ux_queue_full; interlocked).
    pub queue_full: AtomicI64,
    /// Per hooked export: its relay kind string, "" = not relayed (ux_kinds).
    pub kinds: Cell<[[c_char; KINDS + 1]; MAX]>,
    /// The captured calls waiting for the probe (ux_queue; the UI thread).
    pub queue: Cell<[Capture; QUEUE]>,
    /// Captured calls taken so far (ux_queue_head; the UI thread).
    pub queue_head: Cell<u32>,
    /// Captured calls queued so far (ux_queue_tail; the UI thread).
    pub queue_tail: Cell<u32>,
    /// The portable key of a runtime ID in place of world_identity_key (ux_portable_fn; tests substitute).
    pub portable_fn: Cell<Option<PortableFn>>,
    /// Where the arming stopped, or "armed", "restored" (ux_stage).
    pub stage: Cell<CText>,
    /// Hooked exports (ux_count).
    pub count: Cell<u32>,
    /// Per hooked export: its index into the image's AddressOfFunctions (ux_slot).
    pub slot: Cell<[u32; MAX]>,
    /// Per hooked export: X4's RVA the entry held (ux_original).
    pub original: Cell<[u32; MAX]>,
    /// Per hooked export: its name in the image (ux_name).
    pub name: Cell<[CText; MAX]>,
    /// Per hooked export: X4's entry as an address, read by the common handler (ux_target).
    pub target: Cell<[Opaque; MAX]>,
    /// Census calls per hooked export (ux_calls; interlocked, any thread).
    pub calls: [AtomicI64; MAX],
    /// Calls before frames were admitted (ux_boot_calls; interlocked).
    pub boot_calls: AtomicI64,
    /// Calls inside a relay bracket (ux_relayed; interlocked).
    pub relayed: AtomicI64,
    /// Census rows written (ux_rows; interlocked).
    pub rows: AtomicI64,
    /// Census rows over the per-tick limit (ux_dropped; interlocked).
    pub dropped: AtomicI64,
    /// Census rows in the current tick (ux_tick_rows; interlocked).
    pub tick_rows: AtomicI64,
    /// The tick the per-tick count belongs to (ux_tick_seen; any thread, plain as in C).
    pub tick_seen: Cell<u64>,
    /// The probe's relay brackets now open (ux_relay_depth; interlocked).
    pub relay_depth: AtomicI32,
    /// Our page within 4 GB above the image: the common handler, then the stubs (ux_page; kept once allocated).
    pub page: Cell<Address>,
    /// The image's AddressOfFunctions (ux_functions).
    pub functions: Cell<Address>,
    /// The census rows (ux_ring).
    pub ring: [RowCells; RING],
}

/// A zero counter.
#[allow(clippy::declare_interior_mutable_const)]
const ZERO: AtomicI64 = AtomicI64::new(0);

/// The module's state (C's statics, zero but the stage "idle").
pub static STATE: State = State {
    installed: Cell::new(0),
    restored: Cell::new(0),
    mode: Cell::new(0),
    block: Cell::new([0; MAX]),
    blocked: ZERO,
    captured: ZERO,
    unportable: ZERO,
    too_long: ZERO,
    queue_full: ZERO,
    kinds: Cell::new([[0; KINDS + 1]; MAX]),
    queue: Cell::new([NO_CAPTURE; QUEUE]),
    queue_head: Cell::new(0),
    queue_tail: Cell::new(0),
    portable_fn: Cell::new(None),
    stage: Cell::new(CText::of(c"idle")),
    count: Cell::new(0),
    slot: Cell::new([0; MAX]),
    original: Cell::new([0; MAX]),
    name: Cell::new([CText::NULL; MAX]),
    target: Cell::new([Opaque::NULL; MAX]),
    calls: [ZERO; MAX],
    boot_calls: ZERO,
    relayed: ZERO,
    rows: ZERO,
    dropped: ZERO,
    tick_rows: ZERO,
    tick_seen: Cell::new(0),
    relay_depth: AtomicI32::new(0),
    page: Cell::new(Address::new(0)),
    functions: Cell::new(Address::new(0)),
    ring: [NO_ROW; RING],
};

/// C's InterlockedIncrement64 on a counter: the new value.
pub fn bump(counter: &AtomicI64) -> i64 {
    counter.fetch_add(1, x4::Ordering::SeqCst) + 1
}

/// A counter as C's plain read of the volatile word gives it.
pub fn count(counter: &AtomicI64) -> i64 {
    counter.load(x4::Ordering::SeqCst)
}

/// Sets the stage text (ux_stage = "...").
pub fn set_stage(stage: &'static core::ffi::CStr) {
    STATE.stage.set(CText::of(stage));
}
