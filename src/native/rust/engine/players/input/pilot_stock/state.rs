//! What the ported parts keep (C's pstk_* statics under their C names in c_api.rs: pilot_native's arm clears them,
//! pilot_join copies the held tables whole, the tests read them; the held settings' values are Rust's own). The
//! rest of the module's state is still C (players/input/pilot_stock/c_shared.h). Owner: the replay in
//! path_release; the arm before the first tick.
use core::ffi::c_int;

use x4::{AtomicI64, CText, Cell};

use super::c_api::PILOT_SLOTS;
use super::types::{HELD, LOCAL_KEYS, LocalKey, PickState, REPLAY_RANGE_COUNT, REPLAY_STATE_COUNT};

/// The ported parts' state.
#[repr(C, align(16))]
pub struct State {
    /// Each slot's last replayed value of every replayable state id (pstk_held_states).
    pub held_states: Cell<[[u32; REPLAY_STATE_COUNT]; PILOT_SLOTS]>,
    /// Each slot's last replayed value of every replayable range id (pstk_held_ranges).
    pub held_ranges: Cell<[[u32; REPLAY_RANGE_COUNT]; PILOT_SLOTS]>,
    /// Each slot's camera pick of the replayed tick (pstk_picks; pilot_bomb reads it).
    pub picks: Cell<[PickState; PILOT_SLOTS]>,
    /// Release records made (Interlocked; pstk_releases).
    pub releases: AtomicI64,
    /// Events in them (Interlocked; pstk_released_events).
    pub released_events: AtomicI64,
    /// The wall time of this client's last capture (pstk_capture_ms; the tests set it).
    pub capture_ms: Cell<u64>,
    /// The wall time of this client's last save (pstk_hold_ms; session/join writes it).
    pub hold_ms: Cell<u64>,
    /// Stall marks made (Interlocked; pstk_hitches).
    pub hitches: AtomicI64,
    /// The tests' focus: 1 focused, -1 not, 0 the real window (pstk_focus_forced).
    pub focus_forced: Cell<c_int>,
    /// The last local keys, a ring (pstk_local_keys).
    pub local_keys: Cell<[LocalKey; LOCAL_KEYS]>,
    /// Local keys noted (pstk_local_key_count).
    pub local_key_count: Cell<u64>,
    /// Local ranges run (Interlocked; pstk_local_ranges).
    pub local_ranges: AtomicI64,
    /// Scripted local presses (Interlocked; pstk_local_pressed; the scripted part counts them).
    pub local_pressed: AtomicI64,
    /// The session's value of each held setting, noted at the first hold (pstk_held_values; the first bytes).
    pub held_values: Cell<[[u8; 8]; HELD]>,
    /// The values are noted (pstk_held_set; pilot_native's arm and the tests clear it).
    pub held_set: Cell<c_int>,
    /// Values put back (Interlocked; pstk_held_back).
    pub held_back: AtomicI64,
    /// The name of the last one put back (pstk_held_last; "-" before any).
    pub held_last: Cell<CText>,
}

/// The one instance.
pub static STATE: State = State {
    held_states: Cell::new([[0; REPLAY_STATE_COUNT]; PILOT_SLOTS]),
    held_ranges: Cell::new([[0; REPLAY_RANGE_COUNT]; PILOT_SLOTS]),
    picks: Cell::new(
        [PickState { tick: 0, pick: 0, point: [0.0; 4], vector: [0.0; 4], distance: 0.0, pad: [0; 4] };
            PILOT_SLOTS],
    ),
    releases: AtomicI64::new(0),
    released_events: AtomicI64::new(0),
    capture_ms: Cell::new(0),
    hold_ms: Cell::new(0),
    hitches: AtomicI64::new(0),
    focus_forced: Cell::new(0),
    local_keys: Cell::new([LocalKey { tick: 0, id: 0, kind: 0, scripted: 0, pad: [0; 4] }; LOCAL_KEYS]),
    local_key_count: Cell::new(0),
    local_ranges: AtomicI64::new(0),
    local_pressed: AtomicI64::new(0),
    held_values: Cell::new([[0; 8]; HELD]),
    held_set: Cell::new(0),
    held_back: AtomicI64::new(0),
    held_last: Cell::new(CText::of(c"-")),
};
