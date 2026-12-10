//! What the UI replay keeps (C's ui_replay/state.h, less X4's functions and the install's page and patched bytes,
//! which stay C with install.h). The arming and the queue belong to the UI thread; the counters are atomics.
use core::ffi::c_char;

use x4::{AtomicI32, AtomicI64, CText, Cell};

use super::types::{AP_LAST, Event, PILOT_SLOTS, QUEUE, REFUSALS, RING, Refusal, Staged};

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The stage the status shows ("off", "armed", ...).
    pub stage_name: Cell<CText>,
    /// Why the last arming or pass failed.
    pub why: Cell<CText>,
    /// 1 while the hooks are in.
    pub installed: Cell<i32>,
    /// 1 once restored (and before any install).
    pub restored: Cell<i32>,
    /// 1 once the pins were checked.
    pub pins_checked: Cell<i32>,
    /// Non-zero while the probe applies replayed calls (they run as they are).
    pub replaying: AtomicI32,
    /// Past the window: every wrapper is stock again.
    pub stopped: Cell<i32>,
    /// This client's captured events (a ring).
    pub queue: Cell<[Event; QUEUE]>,
    /// The queue's first event.
    pub queue_head: Cell<u32>,
    /// Events in the queue.
    pub queue_count: Cell<u32>,
    /// Staged sections, per slot, by apply tick.
    pub ring: Cell<[[Staged; RING]; PILOT_SLOTS]>,
    /// The refusal rows for the probe's log.
    pub refusals: Cell<[Refusal; REFUSALS]>,
    /// Refusals noted (absolute).
    pub refusal_head: Cell<u32>,
    /// Refusals given out (absolute).
    pub refusal_tail: Cell<u32>,
    /// The receipt of the last apply: its tick.
    pub frame_tick: Cell<u64>,
    /// The receipt's frame hash.
    pub frame_hash: Cell<u64>,
    /// The receipt's results hash.
    pub results_hash: Cell<u64>,
    /// The results' tick.
    pub results_tick: Cell<u64>,
    /// The receipt's events.
    pub frame_events: Cell<u32>,
    /// Events captured.
    pub captured: AtomicI64,
    /// Refusals noted.
    pub refused: AtomicI64,
    /// Events taken into sections.
    pub taken: AtomicI64,
    /// Sections staged.
    pub staged_count: AtomicI64,
    /// Native events applied.
    pub applied_native: AtomicI64,
    /// Lua-run events applied.
    pub applied_lua: AtomicI64,
    /// Stale sections.
    pub stale: AtomicI64,
    /// Calls passed through.
    pub passed: AtomicI64,
    /// Slot scopes started.
    pub scope_start: AtomicI64,
    /// Slot scopes stopped.
    pub scope_stop: AtomicI64,
    /// Slot scopes refused.
    pub scope_refused: AtomicI64,
    /// Nested slot scopes.
    pub scope_nested: AtomicI64,
    /// Applies that found X4's function unavailable.
    pub unavailable: AtomicI64,
    /// Calls the guard refused (not replayed yet).
    pub guard_refused: AtomicI64,
    /// Soft target calls passed.
    pub target_passed: AtomicI64,
    /// Lua-run events that failed.
    pub lua_errors: AtomicI64,
    /// Takes that waited (absent slot or no room).
    pub waits: AtomicI64,
    /// Generic calls applied.
    pub calls_applied: AtomicI64,
    /// Travel left by a stop.
    pub travel_left: AtomicI64,
    /// AutopilotStart targets sent as their sector and place.
    pub ap_placed: AtomicI64,
    /// Of those, rotated.
    pub ap_rotated: AtomicI64,
    /// Of those, unnamed.
    pub ap_unnamed: AtomicI64,
    /// The last such target, as text.
    pub ap_last: Cell<[c_char; AP_LAST]>,
}

/// "-" in a zeroed text buffer (C's `= "-"`).
const fn dash() -> [c_char; AP_LAST] {
    let mut text = [0 as c_char; AP_LAST];
    text[0] = b'-' as c_char;
    text
}

/// The one instance (C's statics).
pub static STATE: State = State {
    stage_name: Cell::new(CText::of(c"off")),
    why: Cell::new(CText::of(c"-")),
    installed: Cell::new(0),
    restored: Cell::new(1),
    pins_checked: Cell::new(0),
    replaying: AtomicI32::new(0),
    stopped: Cell::new(0),
    queue: Cell::new([Event::EMPTY; QUEUE]),
    queue_head: Cell::new(0),
    queue_count: Cell::new(0),
    ring: Cell::new([[Staged::EMPTY; RING]; PILOT_SLOTS]),
    refusals: Cell::new([Refusal::EMPTY; REFUSALS]),
    refusal_head: Cell::new(0),
    refusal_tail: Cell::new(0),
    frame_tick: Cell::new(0),
    frame_hash: Cell::new(0),
    results_hash: Cell::new(0),
    results_tick: Cell::new(0),
    frame_events: Cell::new(0),
    captured: AtomicI64::new(0),
    refused: AtomicI64::new(0),
    taken: AtomicI64::new(0),
    staged_count: AtomicI64::new(0),
    applied_native: AtomicI64::new(0),
    applied_lua: AtomicI64::new(0),
    stale: AtomicI64::new(0),
    passed: AtomicI64::new(0),
    scope_start: AtomicI64::new(0),
    scope_stop: AtomicI64::new(0),
    scope_refused: AtomicI64::new(0),
    scope_nested: AtomicI64::new(0),
    unavailable: AtomicI64::new(0),
    guard_refused: AtomicI64::new(0),
    target_passed: AtomicI64::new(0),
    lua_errors: AtomicI64::new(0),
    waits: AtomicI64::new(0),
    calls_applied: AtomicI64::new(0),
    travel_left: AtomicI64::new(0),
    ap_placed: AtomicI64::new(0),
    ap_rotated: AtomicI64::new(0),
    ap_unnamed: AtomicI64::new(0),
    ap_last: Cell::new(dash()),
};
