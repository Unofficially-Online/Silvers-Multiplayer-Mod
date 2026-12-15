//! Cumulative client-local clocks. BG_STAGE is one block per step, never the sum of
//! three overlapping waits. Difference adjacent phase snapshots to get per-step numbers.
use core::sync::atomic::{AtomicU64, Ordering::Relaxed};

use x4::Row;

use super::super::rows::{BG_FRAME, BG_STAGE, Counter};
use super::{KINDS, Pending, pool::Cost};

/// Match the fixed order of the batch: path, radar, director and movement have no row on the port line.
const ROWS: [Option<&Counter>; KINDS] = [None, None, None, None, Some(&BG_FRAME)];
/// The picture packet's place in the batch.
const FRAME: usize = 4;
/// Per-kind diagnostics collected after publication.
struct Totals {
    /// Thread times added across workers.
    cpu: AtomicU64,
    /// Launch through last chunk, including queue time.
    wall: AtomicU64,
    /// Steps with a result outstanding at the start of the joint wait.
    late: AtomicU64,
    /// Timed blocks without an OS reading.
    missed: AtomicU64,
    /// Nonempty disjoint ranges executed.
    chunks: AtomicU64,
}
/// One writer at the swap, readable by the probe even at shutdown.
static JOBS: [Totals; KINDS] = [const {
    Totals {
        cpu: AtomicU64::new(0),
        wall: AtomicU64::new(0),
        late: AtomicU64::new(0),
        missed: AtomicU64::new(0),
        chunks: AtomicU64::new(0),
    }
}; KINDS];
/// Pool size retained across stop for the last status row.
static WORKERS: AtomicU64 = AtomicU64::new(0);
/// On steps with any kind outstanding.
static OVERRUN: AtomicU64 = AtomicU64::new(0);
/// Freeze and handoff.
static FREEZE: AtomicU64 = AtomicU64::new(0);
/// Wall time inside the sole join, including completion checks.
static WAIT: AtomicU64 = AtomicU64::new(0);
/// Flat validation, ordered publish and serial work.
static APPLY: AtomicU64 = AtomicU64::new(0);
/// Residual original path and radar wait while on.
static PARKED: AtomicU64 = AtomicU64::new(0);
/// Mode and pool size come from the owner, never a worker's speed.
pub(super) fn mode(on: bool, workers: usize) {
    WORKERS.store(workers as u64, Relaxed);
    BG_STAGE.mode(u32::from(on));
    for (row, source) in ROWS.iter().zip(super::SOURCES) {
        if let Some(row) = row {
            row.mode(u32::from(on && source.is_some()));
        }
    }
}

/// The same original parked block in the control phase.
pub(super) fn off(parked: u64) {
    BG_STAGE.block_add(0, parked, 1);
}

/// Use one common deadline for all kinds, even when the first join waited a long time.
pub(super) fn record(pending: Pending, costs: [Cost; KINDS], due: u64, joined: u64, end: u64) {
    let mut late = false;
    let mut items = 0;
    for (i, cost) in costs.into_iter().enumerate() {
        let Some(job) = pending.batch.jobs[i] else { continue };
        let totals = &JOBS[i];
        let wall = cost.end.saturating_sub(pending.launch);
        totals.cpu.fetch_add(cost.cpu, Relaxed);
        totals.wall.fetch_add(wall, Relaxed);
        totals.missed.fetch_add(cost.missed, Relaxed);
        totals.chunks.fetch_add(cost.chunks, Relaxed);
        if cost.end > due {
            totals.late.fetch_add(1, Relaxed);
            late = true;
        }
        items += job.items as u64;
        if let Some(row) = ROWS[i] {
            row.add(job.items as u64, cost.cpu);
        }
    }
    OVERRUN.fetch_add(u64::from(late), Relaxed);
    FREEZE.fetch_add(pending.freeze, Relaxed);
    WAIT.fetch_add(joined - due, Relaxed);
    APPLY.fetch_add(end - joined, Relaxed);
    PARKED.fetch_add(pending.parked, Relaxed);
    BG_STAGE.add(items, 0);
    BG_STAGE.block_add(1, pending.parked + pending.freeze + (end - due), 1);
}

/// The stage's state at the head of the status line: bg=off|armed|on|fault, the pool size.
pub(in crate::perf) fn fields(row: &mut Row<'_>) {
    let state = if !super::healthy() {
        "fault"
    } else if super::refused() {
        "refused"
    } else if super::active() {
        "on"
    } else if super::armed() {
        "armed"
    } else {
        "off"
    };
    row.text("bg", state);
    row.u64("workers", WORKERS.load(Relaxed));
}

/// BG-STAGE's own fields. No clock or counter can affect the world.
pub(in crate::perf) fn stage_fields(row: &mut Row<'_>) {
    row.u64("bg_overrun_steps", OVERRUN.load(Relaxed));
    row.u64("bg_freeze_ns", FREEZE.load(Relaxed));
    row.u64("bg_wait_ns", WAIT.load(Relaxed));
    row.u64("bg_apply_ns", APPLY.load(Relaxed));
    row.u64("bg_parked_ns", PARKED.load(Relaxed));
}

/// BG-FRAME's own fields: the picture packet's kind.
pub(in crate::perf) fn frame_fields(row: &mut Row<'_>) {
    let totals = &JOBS[FRAME];
    row.u64("bg_frame_chunks", totals.chunks.load(Relaxed));
    row.u64("bg_frame_cpu_ns", totals.cpu.load(Relaxed));
    row.u64("bg_frame_cpu_missed", totals.missed.load(Relaxed));
    row.u64("bg_frame_wall_ns", totals.wall.load(Relaxed));
    row.u64("bg_frame_overrun_steps", totals.late.load(Relaxed));
}
