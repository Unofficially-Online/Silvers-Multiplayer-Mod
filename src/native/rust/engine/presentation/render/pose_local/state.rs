//! What pose local keeps: the mode, K, the page, X4's bytes and ours, the counts, and the bodies' visit table.
use core::sync::atomic::{AtomicU32, AtomicU64, AtomicUsize};

/// Our page's size.
pub const PAGE_BYTES: usize = 128;
/// Visit table entries (a power of two).
pub const BODIES: usize = 8192;
/// K when the option gives none.
pub const K_DEFAULT: u32 = 4;
/// Mode: not installed.
pub const OFF: u32 = 0;
/// Mode: X4 decides, would-be skips counted.
pub const COUNT: u32 = 1;
/// Mode: skipped.
pub const ON: u32 = 2;
/// Attempts of the switch while a thread stands inside the bytes.
pub const SWITCH_ATTEMPTS: u32 = 50;

/// The module's state (all atomics: pass 1 may run on several threads).
#[repr(C, align(16))]
pub struct State {
    /// OFF, COUNT or ON (what the page's decision does).
    pub mode: AtomicU32,
    /// Refresh every K visits.
    pub k: AtomicU32,
    /// Our page (0: none yet); never freed.
    pub page: AtomicUsize,
    /// 1 while X4's bytes hold our jump.
    pub installed: AtomicU32,
    /// Where the install / restore stands (an index of STAGES).
    pub stage: AtomicUsize,
    /// Pass-1 visits of undrawn bodies.
    pub visits: AtomicU64,
    /// Of them, skipped (ON) or that would be skipped (COUNT).
    pub skips: AtomicU64,
    /// Visits that found another body in their table entry (counted as refreshes).
    pub collisions: AtomicU64,
    /// Per body: (instance >> 4) << 16 | visits since the last refresh.
    pub bodies: [AtomicU64; BODIES],
}

/// The one state.
pub static STATE: State = State {
    mode: AtomicU32::new(OFF),
    k: AtomicU32::new(K_DEFAULT),
    page: AtomicUsize::new(0),
    installed: AtomicU32::new(0),
    stage: AtomicUsize::new(0),
    visits: AtomicU64::new(0),
    skips: AtomicU64::new(0),
    collisions: AtomicU64::new(0),
    bodies: [const { AtomicU64::new(0) }; BODIES],
};

/// The stages' names (index 0: none yet).
pub const STAGES: [&str; 9] =
    ["none", "pins", "page", "unwind", "switch", "installed", "restore_foreign", "restored", "stuck"];

/// Where the install / restore stands now (a name of STAGES; another name keeps the stage).
pub fn stage_set(name: &str) {
    if let Some(at) = STAGES.iter().position(|s| *s == name) {
        STATE.stage.store(at, core::sync::atomic::Ordering::Relaxed);
    }
}

/// The stage's name.
pub fn stage_name() -> &'static str {
    STAGES.get(STATE.stage.load(core::sync::atomic::Ordering::Relaxed)).copied().unwrap_or("?")
}
