//! Client-local proof of work of the background stage and the picture preparation: BG-STAGE, BG-FRAME and PIC-PREP
//! (the perf line's BG-PATH / BG-RADAR kinds are not carried). Never world state. The rows are one status line
//! (gate.path_parallel_status('background'), tools/dev/native_gate_probe.lua's BACKGROUND rows): per item its mode,
//! units, time and the block clock per slot, then the item's own fields.
use core::sync::atomic::{AtomicU32, AtomicU64, Ordering::Relaxed};

use x4::Row;

/// One item's totals; a phase change updates the mode, never the totals.
pub(crate) struct Counter {
    /// The item's name in the row (its PERFROW name on the perf line, lower case, '-' as '_').
    id: &'static str,
    /// 0 off, 1 active, 2 comparison or observation.
    mode: AtomicU32,
    /// Units completed, as specified for this item.
    acted: AtomicU64,
    /// Measured scope time in nanoseconds.
    spent: AtomicU64,
    /// Block timing per slot (0 off, 1 on, 2 check): operations represented.
    block_n: [AtomicU64; 3],
    /// Block timing per slot: elapsed nanoseconds.
    block_ns: [AtomicU64; 3],
}

impl Counter {
    /// An unarmed counter, including for items absent from a run.
    const fn new(id: &'static str) -> Self {
        Self {
            id,
            mode: AtomicU32::new(0),
            acted: AtomicU64::new(0),
            spent: AtomicU64::new(0),
            block_n: [const { AtomicU64::new(0) }; 3],
            block_ns: [const { AtomicU64::new(0) }; 3],
        }
    }

    /// Account one timed operation of `ns` in the given slot (0 off, 1 on, 2 check), `weight` operations.
    pub(crate) fn block_add(&self, slot: u32, ns: u64, weight: u64) {
        let i = (slot as usize).min(2);
        self.block_n[i].fetch_add(weight, Relaxed);
        self.block_ns[i].fetch_add(ns.saturating_mul(weight), Relaxed);
        if slot != 0 {
            self.spent.fetch_add(ns.saturating_mul(weight), Relaxed);
        }
    }

    /// 0 off, 1 active, 2 comparison or observation.
    pub(crate) fn mode(&self, value: u32) {
        self.mode.store(value, Relaxed);
    }

    /// Add work at the actual branch, even if the phase changed as a helper was finishing.
    pub(crate) fn add(&self, count: u64, ns: u64) {
        if count != 0 {
            self.acted.fetch_add(count, Relaxed);
        }
        if ns != 0 {
            self.spent.fetch_add(ns, Relaxed);
        }
    }

    /// The item's common fields, each key prefixed by its name: mode, acted, ns and the used block slots.
    fn fields(&self, row: &mut Row<'_>) {
        row.key_join(self.id, "_mode").append_uint(self.mode.load(Relaxed));
        row.key_join(self.id, "_acted").append_u64(self.acted.load(Relaxed));
        row.key_join(self.id, "_ns").append_u64(self.spent.load(Relaxed));
        if self.block_n.iter().any(|n| n.load(Relaxed) != 0) {
            for (i, slot) in ["_blk_off", "_blk_on", "_blk_chk"].into_iter().enumerate() {
                row.key_join(self.id, slot).append_u64(self.block_n[i].load(Relaxed));
                row.append_text("/").append_u64(self.block_ns[i].load(Relaxed));
            }
        }
    }
}

/// The background stage as one block per step.
pub(crate) static BG_STAGE: Counter = Counter::new("bg_stage");
/// The stage's picture packet.
pub(crate) static BG_FRAME: Counter = Counter::new("bg_frame");
/// The picture preparation on the step thread.
pub(crate) static PIC_PREP: Counter = Counter::new("pic_prep");

/// The status line: the stage's rows, then PIC-PREP with the picture's fields (mode first).
pub(crate) fn write(row: &mut Row<'_>) {
    super::background::fields(row);
    for counter in [&BG_STAGE, &BG_FRAME, &PIC_PREP] {
        counter.fields(row);
        if core::ptr::eq(counter, &BG_STAGE) {
            super::background::stage_fields(row);
        } else if core::ptr::eq(counter, &BG_FRAME) {
            super::background::frame_fields(row);
        }
    }
    super::picture::fields(row);
}
