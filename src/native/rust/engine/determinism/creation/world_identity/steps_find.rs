//! A small per-step front cache for the sealed saved-ID table. Each owner already validated its slab's
//! table, epoch and count. Zero answers are safe here too. Created IDs are resolved separately, every time.
use crate::determinism::cut_rows::OWN5;
use x4::{AtomicU64, Cell, Ordering::Relaxed, Row};

use super::state::{SLAB_HERE, STATE};
use super::types::CacheSlab;

/// Entries per thread, small enough for repeated lookups in one pass.
const ENTRIES: usize = 256;

/// An exact runtime key and the tick when it was last looked up.
#[derive(Clone, Copy)]
struct Answer {
    /// Runtime zero denotes an empty slot.
    runtime: u64,
    /// Seal-local saved ID or zero.
    saved: u64,
    /// Issued step.
    tick: u64,
}

/// Only the thread that owns the slab writes here.
#[repr(align(64))]
pub struct Memo {
    /// Independent of the larger slab's hash.
    answers: Cell<[Answer; ENTRIES]>,
    /// Repeated queries eligible for reuse.
    hits: AtomicU64,
    /// Saved IDs different from the original path.
    mismatches: AtomicU64,
}

impl Memo {
    /// Unused entries.
    const EMPTY: [Answer; ENTRIES] = [Answer { runtime: 0, saved: 0, tick: 0 }; ENTRIES];

    /// Before the first seal.
    pub const fn new() -> Self {
        Self { answers: Cell::new(Self::EMPTY), hits: AtomicU64::new(0), mismatches: AtomicU64::new(0) }
    }

    /// The slab's epoch, count or table address changed, possibly within this very tick.
    pub fn invalidate(&self) {
        self.answers.set(Self::EMPTY);
    }
}

/// Attribute completed hits before each mode change, keeping the lookup a single-writer path.
pub(crate) fn proof() {
    /// Last observed process-wide sum across the permanent memo slabs.
    static SEEN: AtomicU64 = AtomicU64::new(0);
    if STATE.memo_mode.load(Relaxed) != 0 {
        let hits = STATE.memo.iter().map(|memo| memo.hits.load(Relaxed)).sum::<u64>();
        let delta = hits.saturating_sub(SEEN.fetch_max(hits, Relaxed));
        if delta != 0 {
            OWN5.hit(delta);
        }
    }
}

/// Try the small table before hashing into the larger slab. A shadow hit still uses the original path.
pub fn lookup(runtime: u64, mode: u32, slab: &CacheSlab, original: impl FnOnce() -> u64) -> u64 {
    let timer = OWN5.sample();
    let memo = &STATE.memo[SLAB_HERE.get() as usize];
    let tick = x4::gate::tick();
    let at = (runtime ^ (runtime >> 32)) as usize & (ENTRIES - 1);
    let prior = memo.answers.at(at);
    let hit = prior.runtime == runtime && prior.tick == tick;
    if hit {
        memo.hits.store(memo.hits.load(Relaxed).wrapping_add(1), Relaxed);
        if mode == 1 {
            slab.hits.bump();
            return prior.saved;
        }
    }
    let saved = OWN5.reference(timer.is_some(), original);
    if hit && prior.saved != saved {
        memo.mismatches.fetch_add(1, Relaxed);
    }
    memo.answers.set_at(at, Answer { runtime, saved, tick });
    saved
}

/// The saved-ID counters on PATH_DETERMINISM, which already reports the path's own lookups.
pub fn report(row: &mut Row<'_>) {
    let mode = STATE.memo_mode.load(Relaxed);
    if mode != 0 {
        let mark = row.mark();
        let hits = STATE.memo.iter().map(|memo| memo.hits.load(Relaxed)).sum::<u64>();
        let errors = STATE.memo.iter().map(|memo| memo.mismatches.load(Relaxed)).sum::<u64>();
        row.uint("id_step", mode);
        row.u64("memo_hits", hits);
        row.u64("memo_saved", if mode == 1 { hits } else { 0 });
        row.u64("memo_mismatch", errors);
        row.keep_whole_or_clear(mark, 0);
    }
}
