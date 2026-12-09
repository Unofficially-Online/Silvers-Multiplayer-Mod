//! The switches armed from Lua on the UI thread before the load: keyed applies, the time sync, the overlap and
//! its 'first' candidate, the watched IDs (C's gravidar_key_arm, gravidar_time_arm, gravidar_overlap_mode_of,
//! gravidar_overlap_arm, gravidar_first_arm, gravidar_watch_add).
use x4::data::timer;
use x4::{Ordering, gate, require};

use super::c_api;
use super::state::STATE;
use super::types::{WATCH_MAX, overlap};

/// Arming is allowed: an active booted session, before the load phase and the first tick, on the UI thread.
fn before_load() -> bool {
    gate::active()
        && gate::boot_mode() != 0
        && gate::boot_phase() == 0
        && gate::tick() == 0
        && gate::on_frame_thread()
}

/// Every unit apply of a gated pass keyed (native_gate_gravidar_key_all); too late: whether it is on
/// (C's gravidar_key_arm).
pub fn key_arm() -> bool {
    if !before_load() {
        return STATE.thread.key_all.load(Ordering::Relaxed) != 0;
    }
    STATE.thread.key_all.swap(1, Ordering::SeqCst);
    true
}

/// The radar thread's clock synced before each pass (native_gate_gravidar_time_sync), when X4's own sync still
/// has the pinned bytes; too late: whether it is on (C's gravidar_time_arm).
pub fn time_arm() -> bool {
    if !before_load() {
        return STATE.thread.time_sync.load(Ordering::Relaxed) != 0;
    }
    if !require::pin_ok(&timer::function::SYNC_THREAD_GAME_TIME) {
        return false;
    }
    STATE.thread.time_sync.swap(1, Ordering::SeqCst);
    true
}

/// The overlap mode a Lua text names: 'early' (also for no text), 'pass', 'before', 'after', 'shadow'; OFF for
/// anything else (C's gravidar_overlap_mode_of).
pub fn mode_of(text: Option<&[u8]>) -> i32 {
    match text {
        None | Some(b"early") => overlap::EARLY,
        Some(b"pass") => overlap::PASS,
        Some(b"before") => overlap::BEFORE,
        Some(b"after") => overlap::AFTER,
        Some(b"shadow") => overlap::SHADOW,
        Some(_) => overlap::OFF,
    }
}

/// The overlap armed in `mode` on an installed, active session before the first tick ('shadow' needs its shadow
/// copies installed) (C's gravidar_overlap_arm).
pub fn overlap_arm(mode: i32) -> bool {
    if (mode != overlap::EARLY && !overlap::at_pass(mode))
        || STATE.installed.get() == 0
        || !gate::active()
        || gate::tick() != 0
    {
        return false;
    }
    if mode == overlap::SHADOW && !c_api::shadow_install() {
        return false;
    }
    STATE.overlap.mode.swap(mode, Ordering::SeqCst);
    true
}

/// 'first' (candidate, excluded): the pass-point modes publish before the route calculator's first drain; after a
/// pass-point mode is armed (C's gravidar_first_arm).
pub fn first_arm() -> bool {
    if !overlap::at_pass(STATE.overlap.mode.load(Ordering::SeqCst)) || !gate::active() || gate::tick() != 0 {
        return false;
    }
    STATE.overlap.first.swap(1, Ordering::SeqCst);
    true
}

/// One hex digit's value; 16 for anything but 0-9 and a-f.
fn hex_digit(c: u8) -> u64 {
    match c {
        b'0'..=b'9' => u64::from(c - b'0'),
        b'a'..=b'f' => u64::from(c - b'a' + 10),
        _ => 16,
    }
}

/// A saved ID (16 lowercase hex digits) watched at 1-based `slot`: an armed slot accepts its own ID again,
/// the next free slot appends, anything else refuses (C's gravidar_watch_add).
pub fn watch_add(text: Option<&[u8]>, slot: u32) -> bool {
    let watch = &STATE.watch;
    let count = watch.count.load(Ordering::Relaxed);
    let Some(text) = text else {
        return false;
    };
    if text.len() != 16
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || slot == 0
        || slot as usize > WATCH_MAX
        || slot > (count as u32).wrapping_add(1)
    {
        return false;
    }
    let mut saved = 0u64;
    for &c in text {
        let digit = hex_digit(c);
        if digit > 15 {
            return false;
        }
        saved = (saved << 4) | digit;
    }
    if saved == 0 {
        return false;
    }
    if slot <= count as u32 {
        return watch.ids.at(slot as usize - 1) == saved;
    }
    if (0..count.max(0) as usize).any(|i| watch.ids.at(i) == saved) {
        return false;
    }
    watch.ids.set_at(count as usize, saved);
    watch.count.fetch_add(1, Ordering::SeqCst);
    true
}

/// A 1-based watch slot from Lua: finite, whole, 1..=WATCH_MAX (the Lua method's check).
pub fn watch_slot_ok(slot: f64) -> bool {
    slot.is_finite() && slot >= 1.0 && slot <= WATCH_MAX as f64 && x4::math::floor(slot) == slot
}
