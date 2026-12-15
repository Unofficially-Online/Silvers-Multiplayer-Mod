//! What Speak timer keeps. The arm and the restore run on the UI thread before the first step and at the stop; the
//! tick check on the main thread; speech_local writes the site records and bumps the failures. C-named fields are
//! test-visible.
use x4::{AtomicI64, CText, Cell};

use super::types::{EMPTY_SITE, SITES, SiteRecord};

/// The patch state, the stage and speech_local's records (C's speak_timer.h statics).
#[repr(C, align(16))]
pub struct State {
    /// 1 once armed (both sites ours).
    pub installed: Cell<i32>,
    /// 1 when the restore put X4's bytes back.
    pub restored: Cell<i32>,
    /// 1 while the timer site holds our nops.
    pub patched: Cell<i32>,
    /// 1 while the lipsync site holds our jmp.
    pub lipsync_patched: Cell<i32>,
    /// Tick-check failures (interlocked; speech_local bumps it too).
    pub failures: AtomicI64,
    /// Where the arm or the check stopped, or "armed" (a static C text; speech_local sets it too).
    pub stage: Cell<CText>,
    /// The calls speech_local re-points (written by speech_local).
    pub sites: Cell<[SiteRecord; SITES]>,
    /// The duration call held by speech_language while armed.
    pub duration: Cell<SiteRecord>,
}

/// The one State.
pub static STATE: State = State {
    installed: Cell::new(0),
    restored: Cell::new(0),
    patched: Cell::new(0),
    lipsync_patched: Cell::new(0),
    failures: AtomicI64::new(0),
    stage: Cell::new(CText::of(c"idle")),
    sites: Cell::new([EMPTY_SITE; SITES]),
    duration: Cell::new(EMPTY_SITE),
};
