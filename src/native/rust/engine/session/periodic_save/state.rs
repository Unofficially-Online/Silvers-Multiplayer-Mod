//! What the periodic save keeps (C's psave_* statics). The UI thread arms, the main thread's boundary saves and
//! starts the jobs; each job's thread (the kept C job run) writes its job and the Interlocked counts.
use x4::thread::Handle;
use x4::{Address, AtomicI32, AtomicI64, Cell};

use super::types::{Arming, ChecksFn, JOBS, Job, SaveFn};

/// The periodic save's state.
#[repr(C, align(16))]
pub struct State {
    /// The arming (psave).
    pub arming: Arming,
    /// The jobs: JOBS with a thread, the last one hashed on the step (psave_jobs).
    pub jobs: [Job; JOBS + 1],
    /// The last job's order number (psave_job_seq).
    pub job_seq: Cell<u32>,
    /// Saves hashed and done (psave_saves; Interlocked).
    pub saves: AtomicI32,
    /// Armings and jobs that failed (psave_failures; Interlocked).
    pub failures: AtomicI32,
    /// Raw saves without X4's compress byte (psave_raw_missing).
    pub raw_missing: Cell<u32>,
    /// Jobs hashed on the step (psave_jobs_inline).
    pub jobs_inline: Cell<u32>,
    /// Level saves without X4's level site (psave_level_missing; join's save_level_begin counts).
    pub level_missing: Cell<u32>,
    /// Saves made at a level (psave_level_saves; join's save_level_begin counts).
    pub level_saves: Cell<u32>,
    /// XML files the jobs gzipped (psave_gzip_saves; Interlocked).
    pub gzip_saves: AtomicI32,
    /// Gzips that failed (psave_gzip_failed; Interlocked).
    pub gzip_failed: AtomicI32,
    /// gzip armings that fell back to the level (psave_gzip_level).
    pub gzip_level: Cell<u32>,
    /// The last gzip's time, microseconds (psave_gzip_us_last; Interlocked).
    pub gzip_us_last: AtomicI64,
    /// Tests: the volume's answer (1 or 0; -1 asks Windows) (psave_gzip_volume_test).
    pub gzip_volume_test: Cell<i32>,
    /// Tests: an event every job's thread waits for first (psave_hold_test).
    pub hold_test: Cell<Option<Handle>>,
    /// Tests: their own compress byte (psave_flag_test).
    pub flag_test: Cell<Address>,
    /// The engine's checks (psave_checks; None until the first boundary or a test fills it: the kept C native).
    pub checks: Cell<Option<ChecksFn>>,
    /// X4's save (psave_save; None until the first boundary or a test fills it: the kept C native).
    pub save: Cell<Option<SaveFn>>,
}

/// The one instance.
pub static STATE: State = State {
    arming: Arming::new(),
    jobs: [const { Job::new() }; JOBS + 1],
    job_seq: Cell::new(0),
    saves: AtomicI32::new(0),
    failures: AtomicI32::new(0),
    raw_missing: Cell::new(0),
    jobs_inline: Cell::new(0),
    level_missing: Cell::new(0),
    level_saves: Cell::new(0),
    gzip_saves: AtomicI32::new(0),
    gzip_failed: AtomicI32::new(0),
    gzip_level: Cell::new(0),
    gzip_us_last: AtomicI64::new(0),
    gzip_volume_test: Cell::new(-1),
    hold_test: Cell::new(None),
    flag_test: Cell::new(Address::NULL),
    checks: Cell::new(None),
    save: Cell::new(None),
};
