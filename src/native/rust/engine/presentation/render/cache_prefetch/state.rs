//! What cache prefetch keeps: K, the page, whether X4's bytes hold our jump, where the install stands.
use core::sync::atomic::Ordering::Relaxed;
use core::sync::atomic::{AtomicU32, AtomicU64, AtomicUsize};

/// Our page's size.
pub const PAGE_BYTES: usize = 128;
/// K when the option gives none.
pub const K_DEFAULT: u32 = 4;
/// The largest K (the page's displacement is one signed byte: 8 * K <= 127).
pub const K_MAX: u32 = 15;
/// Attempts of a switch while a thread stands inside the bytes.
pub const SWITCH_ATTEMPTS: u32 = 50;

/// The hint page increments exactly one of these on every visit. The clean pages use neither.
pub static ISSUED: AtomicU64 = AtomicU64::new(0);
/// Cursor of the independent CACHE_PREFETCH status window.
pub static WINDOW: AtomicU64 = AtomicU64::new(0);
/// Hits with fewer than K further children. No hint was issued.
pub static TAIL: AtomicU64 = AtomicU64::new(0);
/// Gate tick at the start of the current measurement window.
pub static SINCE: AtomicU64 = AtomicU64::new(0);

/// The module's state.
#[repr(C, align(16))]
pub struct State {
    /// The lookahead in children of the page as written (0: no page yet).
    pub k: AtomicU32,
    /// Our page (0: none yet); never freed.
    pub page: AtomicUsize,
    /// 1 while X4's bytes hold our jump.
    pub installed: AtomicU32,
    /// The selected page counts visits instead of issuing hints.
    pub counting: AtomicU32,
    /// Where the install / restore stands (an index of STAGES).
    pub stage: AtomicU32,
    /// Installs done (each a switch of X4's bytes to our jump).
    pub installs: AtomicU64,
    /// Restores done.
    pub restores: AtomicU64,
}

/// The one state.
pub static STATE: State = State {
    k: AtomicU32::new(0),
    page: AtomicUsize::new(0),
    installed: AtomicU32::new(0),
    counting: AtomicU32::new(0),
    stage: AtomicU32::new(0),
    installs: AtomicU64::new(0),
    restores: AtomicU64::new(0),
};

/// The stages' names (the status row's stage=).
pub const STAGES: [&str; 9] =
    ["none", "installed", "restored", "pins", "page", "switch", "unwind", "restore_foreign", "stuck"];

/// Where the install / restore stands now (a name of STAGES; an unknown name keeps the stage).
pub fn stage_set(name: &str) {
    if let Some(k) = STAGES.iter().position(|s| *s == name) {
        STATE.stage.store(k as u32, Relaxed);
    }
}

/// The stage's name.
pub fn stage_name() -> &'static str {
    STAGES.get(STATE.stage.load(Relaxed) as usize).copied().unwrap_or("?")
}
