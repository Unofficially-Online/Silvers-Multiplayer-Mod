//! One persistent pool for one outstanding batch. The frame thread is the sole producer.
//! A wake publishes every frozen input. An idle flag publishes the helper's entire output.
//! The events are only parking aids. A stale completion signal cannot authorize publication.
use core::sync::atomic::{AtomicBool, AtomicU32, AtomicUsize, Ordering};

use x4::thread::{self, Handle, WAIT_FOREVER, WAIT_SIGNALLED};
use x4::{Address, Cell, os};

use super::{Batch, KINDS};

/// Leave space for the frame thread and the engine's own jobs on the reference machine.
pub(super) const LIMIT: usize = 8;
/// Waiting for work or finished writing this generation.
const IDLE: u32 = 0;
/// Read the published batch.
const RUN: u32 = 1;
/// No more reads. Exit before handles are closed.
const EXIT: u32 = 2;

/// Measured around a whole run of chunks of one kind on one worker.
#[derive(Clone, Copy, Default)]
pub(super) struct Cost {
    /// Kernel and user time, in nanoseconds. Windows charges this in coarse increments.
    pub cpu: u64,
    /// Blocks for which the OS could not supply CPU time.
    pub missed: u64,
    /// Last result written, on the same monotonic clock as the frame boundary.
    pub end: u64,
    /// Number of completed chunks.
    pub chunks: u64,
}

impl Cost {
    /// Merge worker totals without adding overlapping wall times.
    fn add(&mut self, part: Self) {
        self.cpu += part.cpu;
        self.missed += part.missed;
        self.end = self.end.max(part.end);
        self.chunks += part.chunks;
    }
}

/// Stable handles from startup to thread exit. Only the worker writes its result while running.
struct Worker {
    /// Auto-reset start event.
    wake: Cell<Option<Handle>>,
    /// Auto-reset completion event.
    done: Cell<Option<Handle>>,
    /// Observe unexpected thread exit as well as normal completion.
    thread: Cell<Option<Handle>>,
    /// Job handoff and completion fence.
    state: AtomicU32,
    /// Metrics for the last completed batch.
    costs: Cell<[Cost; KINDS]>,
}

/// Slots are allocated once. No allocation, locks or OS calls per item.
static WORKERS: [Worker; LIMIT] = [const {
    Worker {
        wake: Cell::new(None),
        done: Cell::new(None),
        thread: Cell::new(None),
        state: AtomicU32::new(IDLE),
        costs: Cell::new([Cost { cpu: 0, missed: 0, end: 0, chunks: 0 }; KINDS]),
    }
}; LIMIT];
/// Published once before waking any helper and immutable until every helper has joined.
static INPUT: Cell<Batch> = Cell::new(Batch::EMPTY);
/// Only ownership of chunks is dynamic. The boundaries are fixed by the source.
static NEXT: [AtomicUsize; KINDS] = [const { AtomicUsize::new(0) }; KINDS];
/// Number of helpers started, including any that could not be woken this step.
static COUNT: AtomicUsize = AtomicUsize::new(0);
/// One generation at a time: a second submit before the join is refused.
static BUSY: AtomicBool = AtomicBool::new(false);

/// GetThreadTimes returns kernel + user in units of 100 ns.
fn cpu() -> Option<u64> {
    thread::current().times().map(|(kernel, user)| (kernel + user) * 100)
}

/// Drain one kind. Claim indices, never objects. The half-open ranges also fix the short tail.
fn drain(batch: &Batch, kind: usize) -> Cost {
    let mut cost = Cost::default();
    let Some(job) = batch.jobs[kind] else { return cost };
    let next = || NEXT[kind].fetch_add(1, Ordering::Relaxed);
    let mut index = next();
    if index >= job.chunks() {
        return cost;
    }
    let before = cpu();
    while index < job.chunks() {
        let first = index * job.width;
        (job.run)(first, first.saturating_add(job.width).min(job.items));
        cost.chunks += 1;
        index = next();
    }
    cost.end = os::now_ns();
    match before.zip(cpu()) {
        Some((a, b)) => cost.cpu = b.saturating_sub(a),
        None => cost.missed = 1,
    }
    cost
}

/// Stagger first choices so a large path batch cannot queue all radar and AI work behind it.
extern "system" fn worker(argument: Address) -> u32 {
    let i = argument.value() - 1;
    let slot = &WORKERS[i];
    let (Some(wake), Some(done)) = (slot.wake.get(), slot.done.get()) else { return 1 };
    while wake.wait(WAIT_FOREVER) == WAIT_SIGNALLED {
        match slot.state.load(Ordering::Acquire) {
            EXIT => return 0,
            RUN => {}
            _ => return 1,
        }
        let batch = INPUT.get();
        let mut costs = [Cost::default(); KINDS];
        for offset in 0..KINDS {
            let kind = (i + offset) % KINDS;
            costs[kind] = drain(&batch, kind);
        }
        slot.costs.set(costs);
        slot.state.store(IDLE, Ordering::Release);
        if !done.set() {
            return 1;
        }
    }
    1
}

/// Install all requested workers or report a failed arm. Never change job selection on a short pool.
pub(super) fn start(count: usize) -> bool {
    if !(1..=LIMIT).contains(&count) || size() != 0 {
        return false;
    }
    for (i, slot) in WORKERS[..count].iter().enumerate() {
        slot.wake.set(thread::event_create(false, false));
        slot.done.set(thread::event_create(false, false));
        slot.state.store(IDLE, Ordering::Release);
        if slot.wake.get().is_some() && slot.done.get().is_some() {
            slot.thread.set(thread::start(0, worker, Address::new(i + 1), 0));
        }
        COUNT.store(i + 1, Ordering::Release);
        if slot.thread.get().is_none() {
            stop();
            return false;
        }
    }
    true
}

/// Actual worker count for status and for testing unequal pools.
pub(super) fn size() -> usize {
    COUNT.load(Ordering::Acquire)
}

/// Serialize the two producers. Drain a partial launch before returning control to an input owner.
pub(super) fn submit(batch: Batch) -> bool {
    if size() == 0 || BUSY.swap(true, Ordering::AcqRel) {
        return false;
    }
    INPUT.set(batch);
    for cursor in &NEXT {
        cursor.store(0, Ordering::Relaxed);
    }
    for slot in &WORKERS[..size()] {
        slot.state.store(RUN, Ordering::Release);
        if !slot.wake.get().is_some_and(Handle::set) {
            slot.state.store(IDLE, Ordering::Release);
            join();
            return false;
        }
    }
    true
}

/// Only block for a helper that has not published its result. Also observe a lost worker.
fn wait(slot: &Worker) -> bool {
    while slot.state.load(Ordering::Acquire) == RUN {
        let (Some(done), Some(worker)) = (slot.done.get(), slot.thread.get()) else { return false };
        if thread::wait_any(&[done, worker], WAIT_FOREVER) != WAIT_SIGNALLED {
            return false;
        }
    }
    true
}

/// Complete every outstanding worker even after a fault. A failed join never permits apply.
pub(super) fn join() -> bool {
    let mut ok = true;
    for slot in &WORKERS[..size()] {
        ok &= wait(slot);
    }
    ok
}

/// Reduce after the wait timer has stopped, off the measured wait path.
pub(super) fn costs() -> [Cost; KINDS] {
    let mut total = [Cost::default(); KINDS];
    for slot in &WORKERS[..size()] {
        for (dst, src) in total.iter_mut().zip(slot.costs.get()) {
            dst.add(src);
        }
    }
    BUSY.store(false, Ordering::Release);
    total
}

/// Drain, exit, join, then close. Retain failed handles for the next restore attempt.
pub(super) fn stop() -> bool {
    let mut ok = true;
    for slot in &WORKERS[..size()] {
        if let Some(handle) = slot.thread.get() {
            wait(slot);
            slot.state.store(EXIT, Ordering::Release);
            if !slot.wake.get().is_some_and(Handle::set) || handle.wait(WAIT_FOREVER) != WAIT_SIGNALLED {
                ok = false;
                continue;
            }
            handle.close();
            slot.thread.set(None);
        }
        for event in [&slot.wake, &slot.done] {
            if let Some(handle) = event.get() {
                handle.close();
                event.set(None);
            }
        }
    }
    if ok {
        COUNT.store(0, Ordering::Release);
        BUSY.store(false, Ordering::Release);
    }
    ok
}
