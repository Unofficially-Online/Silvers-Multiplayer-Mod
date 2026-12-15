//! An earlier join for the real render call. Positional effects can retire during Move even
//! when the previous view bank stays put. Finish the callback before returning to Move.
//! The value-only camera/HUD pass still uses the normal post-wait generation.
use core::sync::atomic::{AtomicU64, Ordering};

use x4::{Cell, Row, gate, os};

use super::events_lock as events;
use super::{early, picture_read, stats};

/// The parked experimental placement. Never run GameRender again in the ordinary batch.
pub(super) const MODE: u32 = 3;
/// The same placement with our display scopes around the call, the HUD boxes projected on the
/// frame thread, and X4's event posts and deliveries serialized while the job runs.
pub(super) const SCOPED: u32 = 4;

/// The job's call (the submitting thread owns these cells except inside the single joined job).
static INPUT: Cell<Option<early::Call>> = Cell::new(None);
/// The job's receipt.
static OUTPUT: Cell<Option<early::Done>> = Cell::new(None);
/// The last tick claimed.
static LAST: AtomicU64 = AtomicU64::new(0);
/// Jobs run.
static PASSES: AtomicU64 = AtomicU64::new(0);
/// Their wall time, ns.
static WALL: AtomicU64 = AtomicU64::new(0);
/// Their helper CPU time, ns.
static CPU: AtomicU64 = AtomicU64::new(0);
/// Jobs without a CPU reading.
static CPU_MISSED: AtomicU64 = AtomicU64::new(0);
/// Steps without a job (no published bank, no call, no event lock, no receipt).
static MISSES: AtomicU64 = AtomicU64::new(0);
/// Second passes through the same step.
static REPEATS: AtomicU64 = AtomicU64::new(0);
/// Failed fences (the stage stops).
static FAULTS: AtomicU64 = AtomicU64::new(0);

/// Avoid probing the pool or the radar owner in all other modes.
pub fn enabled() -> bool {
    matches!(super::MODE.load(Ordering::Acquire), MODE | SCOPED)
}

/// The mode that keeps the ordinary slot's display work.
fn scoped() -> bool {
    super::MODE.load(Ordering::Acquire) == SCOPED
}

/// Never replace an outstanding receipt on a second pass through the same step.
fn claim(last: &AtomicU64, tick: u64) -> bool {
    tick > 1 && last.swap(tick, Ordering::Relaxed) != tick
}

/// Only the claimed ordinal can enter the engine.
fn run(first: usize, end: usize) {
    if first == 0 && end == 1 {
        let run = if scoped() { early::run_scoped } else { early::run };
        OUTPUT.set(INPUT.get().and_then(run));
    }
}

/// Called between the normal release and wait. The supplied transport must join before
/// returning CPU time and missed samples. A transport failure must stop the stage.
pub fn prepare(dispatch: impl FnOnce(fn(usize, usize)) -> Option<(u64, u64)>) -> bool {
    if !enabled() || !gate::active() || gate::boot_phase() != 3 || !gate::on_frame_thread() {
        return true;
    }
    let tick = gate::tick();
    if tick <= 1 || !stats::healthy() {
        return true;
    }
    if !claim(&LAST, tick) {
        REPEATS.fetch_add(1, Ordering::Relaxed);
        return true;
    }
    let Some(call) = picture_read::published().and_then(|bank| early::freeze(tick, bank)) else {
        MISSES.fetch_add(1, Ordering::Relaxed);
        return true;
    };
    let guarded = scoped();
    if guarded && !events::ready() {
        MISSES.fetch_add(1, Ordering::Relaxed);
        return true;
    }
    INPUT.set(Some(call));
    OUTPUT.set(None);
    let start = os::now_ns();
    events::arm(guarded);
    let dispatched = dispatch(run);
    events::arm(false);
    let Some((cpu, missed)) = dispatched else {
        // Do not touch either cell after a failed fence.
        FAULTS.fetch_add(1, Ordering::Relaxed);
        return false;
    };
    WALL.fetch_add(os::now_ns().saturating_sub(start), Ordering::Relaxed);
    PASSES.fetch_add(1, Ordering::Relaxed);
    CPU.fetch_add(cpu, Ordering::Relaxed);
    CPU_MISSED.fetch_add(missed, Ordering::Relaxed);
    INPUT.set(None);
    if let Some(done) = OUTPUT.get() {
        OUTPUT.set(None);
        early::join(done);
    } else {
        MISSES.fetch_add(1, Ordering::Relaxed);
    }
    true
}

/// The dispatch clock sits inside the joint wait. It is not additional step time.
pub(super) fn fields(row: &mut Row<'_>) {
    if !enabled() && PASSES.load(Ordering::Relaxed) == 0 {
        return;
    }
    row.u64("park_n", PASSES.load(Ordering::Relaxed));
    row.u64("park_ns", WALL.load(Ordering::Relaxed));
    row.u64("park_cpu_ns", CPU.load(Ordering::Relaxed));
    row.u64("park_cpu_missed", CPU_MISSED.load(Ordering::Relaxed));
    row.u64("park_miss", MISSES.load(Ordering::Relaxed));
    row.u64("park_dup", REPEATS.load(Ordering::Relaxed));
    row.u64("park_fault", FAULTS.load(Ordering::Relaxed));
}

/// Exercise the phase mapping and duplicate protection without touching a session.
pub(super) fn selftest() -> bool {
    let last = AtomicU64::new(0);
    [0, 1, 2, MODE, SCOPED, super::UNREAD].map(super::bucket) == [0, 1, 2, 1, 1, 0]
        && !claim(&last, 1)
        && claim(&last, 2)
        && !claim(&last, 2)
        && claim(&last, 3)
}
