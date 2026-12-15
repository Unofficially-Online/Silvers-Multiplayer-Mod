//! What pilot inputs keep: the slots, the two record rings, the window and its install, the parking of X4's
//! controls, the presence of each slot, the join notes, the counters of the status row, and the flags of the
//! pilot modules included after this one (each written by its own module, read here and by the stop row).
//! C reads and writes every field under its C name through the generated shell (c_api.rs `state`).
use core::ffi::{c_char, c_int, c_uint};
use x4::{Address, AtomicI32, AtomicI64, CText, Cell};

use super::types::{LOCAL_RING, PilotLocal, PilotSlot, PilotStaged, RING, SLOTS};

/// The slot count as an array length.
const SLOT_COUNT: usize = SLOTS as usize;

/// The delay of a record captured at a tick (pilot_early's 'follows' mode).
pub type DelayOfFn = extern "C" fn(u64) -> c_uint;
/// Whether a delay reduction leaves no input record at the proposed tick.
pub type QuietOfFn = extern "C" fn(u64) -> c_int;
/// A neighbour's lookup of a saved ship (pilot_death's pass).
pub type FindFn = extern "C" fn(x4::c::Opaque, u64, c_uint) -> x4::c::Opaque;
/// The tests' stand-in for X4's magnet feedback.
pub type FeedbackFn = extern "C" fn(c_int);

/// The config set at arming, the window and the request entry's install.
pub struct Window {
    /// Seen by C as `pilot_slot_count`.
    pub slot_count: Cell<c_uint>,
    /// Seen by C as `pilot_source`.
    pub source: Cell<c_uint>,
    /// Seen by C as `pilot_delay`.
    pub delay: Cell<c_uint>,
    /// Seen by C as `pilot_suppress`.
    pub suppress: Cell<c_uint>,
    /// Seen by C as `pilot_delay_of`.
    pub delay_of: Cell<Option<DelayOfFn>>,
    /// Seen by C as the quiet proposal predicate pilot_quiet_of.
    pub quiet_of: Cell<Option<QuietOfFn>>,
    /// Seen by C as `pilot_held`.
    pub held: Cell<c_int>,
    /// Seen by C as `pilot_start`.
    pub start: Cell<u64>,
    /// Seen by C as `pilot_stop`.
    pub stop: Cell<u64>,
    /// Seen by C as `pilot_frames`.
    pub frames: Cell<u64>,
    /// Seen by C as `pilot_frame_tick`.
    pub frame_tick: Cell<u64>,
    /// Seen by C as `pilot_original_word`.
    pub original_word: Cell<u64>,
    /// Seen by C as `pilot_patched_word`.
    pub patched_word: Cell<u64>,
    /// Seen by C as `pilot_armed`.
    pub armed: Cell<c_int>,
    /// Seen by C as `pilot_installed`.
    pub installed: Cell<c_int>,
    /// Seen by C as `pilot_restored`.
    pub restored: Cell<c_int>,
    /// Seen by C as `pilot_capture_checked`.
    pub capture_checked: Cell<c_int>,
    /// Seen by C as `pilot_suppress_checked`.
    pub suppress_checked: Cell<c_int>,
    /// Seen by C as `pilot_live`.
    pub live: AtomicI32,
    /// Seen by C as `pilot_stage`.
    pub stage: Cell<CText>,
    /// Seen by C as `pilot_stock_slots`.
    pub stock_slots: Cell<c_uint>,
    /// Seen by C as `pilot_early`.
    pub early: Cell<c_int>,
}

/// The parking of X4's local controls.
pub struct Parking {
    /// Seen by C as `pilot_controls_owned`.
    pub owned: Cell<c_int>,
    /// Seen by C as `pilot_controls_base`.
    pub base: Cell<u32>,
    /// Seen by C as `pilot_controls_seen`.
    pub seen: Cell<u32>,
    /// Seen by C as `pilot_controls_contexts`.
    pub contexts: Cell<c_uint>,
    /// Seen by C as `pilot_controls_flight`.
    pub flight: Cell<c_uint>,
    /// Seen by C as `pilot_controls_authority`.
    pub authority: Cell<c_uint>,
    /// Seen by C as `pilot_controls_retakes`.
    pub retakes: Cell<i64>,
    /// Seen by C as `pilot_controls_ui_passes`.
    pub ui_passes: Cell<i64>,
    /// Seen by C as `pilot_controls_refreshes`.
    pub refreshes: Cell<i64>,
    /// Seen by C as `pilot_neutral`.
    pub neutral: Cell<i64>,
    /// Seen by C as `pilot_controls_counter_ptr`.
    pub counter: Cell<*mut u32>,
    /// Seen by C as `pilot_controls_present`.
    pub present: Cell<c_int>,
}

/// The counters of the status row (Interlocked).
pub struct Counters {
    /// Seen by C as `pilot_failures`.
    pub failures: AtomicI64,
    /// Seen by C as `pilot_open`.
    pub open: AtomicI64,
    /// Seen by C as `pilot_restore_open`.
    pub restore_open: AtomicI64,
    /// Seen by C as `pilot_calls`.
    pub calls: AtomicI64,
    /// Seen by C as `pilot_frame_applied`.
    pub frame_applied: AtomicI64,
    /// Seen by C as `pilot_frame_receipt`.
    pub frame_receipt: AtomicI64,
    /// Seen by C as `pilot_applied`.
    pub applied: AtomicI64,
    /// Seen by C as `pilot_receipt`.
    pub receipt: AtomicI64,
    /// Seen by C as `pilot_missing`.
    pub missing: AtomicI64,
    /// Seen by C as `pilot_late`.
    pub late: AtomicI64,
    /// Seen by C as `pilot_unresolved`.
    pub unresolved: AtomicI64,
    /// Seen by C as `pilot_no_solver`.
    pub no_solver: AtomicI64,
    /// Seen by C as `pilot_bad_limits`.
    pub bad_limits: AtomicI64,
    /// Seen by C as `pilot_forced`.
    pub forced: AtomicI64,
    /// Seen by C as `pilot_staged_count`.
    pub staged: AtomicI64,
    /// Seen by C as `pilot_captures`.
    pub captures: AtomicI64,
    /// Seen by C as `pilot_highway_ticks`.
    pub highway_ticks: AtomicI64,
    /// New hulls accepted before the input window, visible to C as `pilot_slots_made`.
    pub made: AtomicI64,
    /// Seen by C as `pilot_bare`.
    pub bare: AtomicI64,
}

/// Who is at a slot: absent, rejoinable and dropped slots (bit s-1: slot s).
pub struct Presence {
    /// Seen by C as `pilot_absent`.
    pub absent: Cell<c_uint>,
    /// Seen by C as `pilot_rejoin`.
    pub rejoin: Cell<c_uint>,
    /// Seen by C as `pilot_from`.
    pub from: Cell<[u64; SLOT_COUNT]>,
    /// Seen by C as `pilot_until`.
    pub until: Cell<[u64; SLOT_COUNT]>,
    /// Seen by C as `pilot_enroll`.
    pub enroll: Cell<[u64; SLOT_COUNT]>,
    /// Seen by C as `pilot_absent_skips`.
    pub absent_skips: AtomicI64,
    /// Seen by C as `pilot_dropped`.
    pub dropped: Cell<c_uint>,
    /// Seen by C as `pilot_drop_from`.
    pub drop_from: Cell<[u64; SLOT_COUNT]>,
    /// Seen by C as `pilot_drop_skips`.
    pub drop_skips: AtomicI64,
    /// Seen by C as `pilot_view_present`.
    pub view_present: Cell<c_int>,
}

/// Joining inside the window: the control state noted at T and the joiner's resume.
pub struct Join {
    /// Seen by C as `pjoin_park_tick`.
    pub park_tick: Cell<u64>,
    /// Seen by C as `pjoin_last_park`.
    pub last_park: Cell<u64>,
    /// Seen by C as `pjoin_parks`.
    pub parks: AtomicI64,
    /// Seen by C as `pjoin_controls`.
    pub controls: Cell<[c_char; 192]>,
    /// Seen by C as `pjoin_in_window_diag`.
    pub in_window_diag: Cell<c_int>,
    /// Seen by C as `pjoin_resume_pending`.
    pub resume_pending: Cell<c_int>,
    /// Seen by C as `pjoin_resume_done`.
    pub resume_done: Cell<c_int>,
    /// Seen by C as `pjoin_slotk_quats`.
    pub slotk_quats: Cell<c_int>,
    /// Seen by C as `pjoin_slotk_mask`.
    pub slotk_mask: Cell<c_uint>,
}

/// Slot ships resolved as highway traffic: the first tick and its slot.
pub struct Highway {
    /// Seen by C as `pilot_highway_first`.
    pub first: Cell<u64>,
    /// Seen by C as `pilot_highway_slot`.
    pub slot: Cell<c_uint>,
}

/// The flags of the pilot modules included after this one (each its own stop reason).
pub struct Neighbours {
    /// Seen by C as `pslot_failed`.
    pub slots_failed: Cell<c_int>,
    /// Seen by C as `pres_failed`.
    pub present_failed: Cell<c_int>,
    /// Seen by C as `pchair_failed`.
    pub chair_failed: Cell<c_int>,
    /// Seen by C as `phelm_failed`.
    pub helm_failed: Cell<c_int>,
    /// Seen by C as `ptele_failed`.
    pub teleport_failed: Cell<c_int>,
    /// Seen by C as `pdeath_armed`.
    pub death_armed: Cell<c_int>,
    /// Seen by C as `pdeath_failed`.
    pub death_failed: Cell<c_int>,
    /// Seen by C as `pdeath_dead`.
    pub death_dead: Cell<c_uint>,
    /// Seen by C as `pdeath_find`.
    pub death_find: Cell<Option<FindFn>>,
    /// Seen by C as `pdeath_map`.
    pub death_map: Cell<Address>,
    /// Seen by C as `pdeath_player`.
    pub death_player: Cell<Address>,
    /// Seen by C as `uirep_armed`.
    pub replay_armed: Cell<c_int>,
    /// Seen by C as `uirep_failed`.
    pub replay_failed: Cell<c_int>,
    /// Seen by C as `uirep_families`.
    pub replay_families: Cell<c_uint>,
    /// Seen by C as `uirep_ui_depth`.
    pub replay_ui_depth: AtomicI32,
}

/// Another slot's container magnet: the tests' feedback, the counts, the pins' state.
pub struct Magnet {
    /// Seen by C as `pmag_feedback_test`.
    pub feedback_test: Cell<Option<FeedbackFn>>,
    /// Seen by C as `pmag_own`.
    pub own: AtomicI64,
    /// Seen by C as `pmag_kept`.
    pub kept: AtomicI64,
    /// Seen by C as `pmag_plain`.
    pub plain: AtomicI64,
    /// Seen by C as `pmag_pins_state`.
    pub pins_state: Cell<c_int>,
}

/// Everything pilot inputs keep.
#[repr(C, align(16))]
pub struct State {
    /// Seen by C as `pilot_slots`.
    pub slots: Cell<[PilotSlot; SLOT_COUNT]>,
    /// Seen by C as `pilot_ring`.
    pub ring: Cell<[PilotStaged; RING as usize]>,
    /// Seen by C as `pilot_locals`.
    pub locals: Cell<[PilotLocal; LOCAL_RING]>,
    /// The window group.
    pub window: Window,
    /// The parking group.
    pub parking: Parking,
    /// The counters group.
    pub counters: Counters,
    /// The presence group.
    pub presence: Presence,
    /// The join group.
    pub join: Join,
    /// The highway group.
    pub highway: Highway,
    /// The neighbours group.
    pub neighbours: Neighbours,
    /// The magnet group.
    pub magnet: Magnet,
}

/// The one instance: C sees every field under its C name.
pub static STATE: State = State {
    slots: Cell::new([PilotSlot::EMPTY; SLOT_COUNT]),
    ring: Cell::new([PilotStaged::EMPTY; RING as usize]),
    locals: Cell::new([PilotLocal::EMPTY; LOCAL_RING]),
    window: Window {
        slot_count: Cell::new(0),
        source: Cell::new(0),
        delay: Cell::new(0),
        suppress: Cell::new(0),
        delay_of: Cell::new(None),
        quiet_of: Cell::new(None),
        held: Cell::new(0),
        start: Cell::new(0),
        stop: Cell::new(0),
        frames: Cell::new(0),
        frame_tick: Cell::new(0),
        original_word: Cell::new(0),
        patched_word: Cell::new(0),
        armed: Cell::new(0),
        installed: Cell::new(0),
        restored: Cell::new(0),
        capture_checked: Cell::new(0),
        suppress_checked: Cell::new(0),
        live: AtomicI32::new(0),
        stage: Cell::new(CText::of(c"off")),
        stock_slots: Cell::new(0),
        early: Cell::new(0),
    },
    parking: Parking {
        owned: Cell::new(0),
        base: Cell::new(0),
        seen: Cell::new(0),
        contexts: Cell::new(0),
        flight: Cell::new(0),
        authority: Cell::new(2),
        retakes: Cell::new(0),
        ui_passes: Cell::new(0),
        refreshes: Cell::new(0),
        neutral: Cell::new(0),
        counter: Cell::new(core::ptr::null_mut()),
        present: Cell::new(0),
    },
    counters: Counters {
        failures: AtomicI64::new(0),
        open: AtomicI64::new(0),
        restore_open: AtomicI64::new(0),
        calls: AtomicI64::new(0),
        frame_applied: AtomicI64::new(0),
        frame_receipt: AtomicI64::new(0),
        applied: AtomicI64::new(0),
        receipt: AtomicI64::new(0),
        missing: AtomicI64::new(0),
        late: AtomicI64::new(0),
        unresolved: AtomicI64::new(0),
        no_solver: AtomicI64::new(0),
        bad_limits: AtomicI64::new(0),
        forced: AtomicI64::new(0),
        staged: AtomicI64::new(0),
        captures: AtomicI64::new(0),
        highway_ticks: AtomicI64::new(0),
        made: AtomicI64::new(0),
        bare: AtomicI64::new(0),
    },
    presence: Presence {
        absent: Cell::new(0),
        rejoin: Cell::new(0),
        from: Cell::new([0; SLOT_COUNT]),
        until: Cell::new([0; SLOT_COUNT]),
        enroll: Cell::new([0; SLOT_COUNT]),
        absent_skips: AtomicI64::new(0),
        dropped: Cell::new(0),
        drop_from: Cell::new([0; SLOT_COUNT]),
        drop_skips: AtomicI64::new(0),
        view_present: Cell::new(0),
    },
    join: Join {
        park_tick: Cell::new(0),
        last_park: Cell::new(0),
        parks: AtomicI64::new(0),
        controls: Cell::new([0; 192]),
        in_window_diag: Cell::new(0),
        resume_pending: Cell::new(0),
        resume_done: Cell::new(0),
        slotk_quats: Cell::new(0),
        slotk_mask: Cell::new(0),
    },
    highway: Highway { first: Cell::new(0), slot: Cell::new(0) },
    neighbours: Neighbours {
        slots_failed: Cell::new(0),
        present_failed: Cell::new(0),
        chair_failed: Cell::new(0),
        helm_failed: Cell::new(0),
        teleport_failed: Cell::new(0),
        death_armed: Cell::new(0),
        death_failed: Cell::new(0),
        death_dead: Cell::new(0),
        death_find: Cell::new(None),
        death_map: Cell::new(Address::NULL),
        death_player: Cell::new(Address::NULL),
        replay_armed: Cell::new(0),
        replay_failed: Cell::new(0),
        replay_families: Cell::new(0),
        replay_ui_depth: AtomicI32::new(0),
    },
    magnet: Magnet {
        feedback_test: Cell::new(None),
        own: AtomicI64::new(0),
        kept: AtomicI64::new(0),
        plain: AtomicI64::new(0),
        pins_state: Cell::new(0),
    },
};
