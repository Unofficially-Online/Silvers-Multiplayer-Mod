//! A conservative, shadow-only "clean below" bit. X4 always visits every edge. Predict from the last
//! completed visit, then independently reduce the current walk bottom up. The next visit of a sibling
//! (or a shallower edge) closes the open recursion frames, and a tick boundary closes the final branch.
//! Only the simulation thread touches the history, stack or totals. A changed object, parent, either
//! bank, pending flags, attachments, a cache specification or a dying object rejects a prediction.
//! A write below an unchanged parent can still invalidate its bit between visits. Count these misses.
//! Do not use this predictor to bypass X4 until all writers are covered.
use core::sync::atomic::AtomicUsize;

use x4::Ordering::{AcqRel, Acquire, Relaxed};
use x4::hook::Code;
use x4::patch::{Answer, Entry, StubBytes};
use x4::{Address, AtomicU64, Cell, OwnTable, Row, gate, os};

use super::x4_needs::{self, FLAGS_AT, STOLEN, at};

/// Lua-only diagnostic mode.
pub const VERIFY: u32 = 17;
/// The page remains allocated across restores for threads finishing the stub.
pub static PAGE: AtomicUsize = AtomicUsize::new(0);
/// Upper bound on live nested calls. An overflow poisons the enclosing branch.
const LIMIT: usize = 128;
/// Full identities are compared, so a collision costs only an opportunity.
const SLOTS: usize = 1 << 17;
/// Addresses of the component and its live owner, runtime ID, live children and both vector bounds.
pub type Key = [u64; 8];
/// Epoch, step, key and the previous parent's runtime ID. A zero epoch means dirty or unseen.
type History = OwnTable<[u64; 11], SLOTS>;
/// Allocated only on explicit verify. Old addresses are compared as integers and never dereferenced.
static HISTORY: Cell<Option<History>> = Cell::new(None);
/// Disarm, rearm and invalidation at a writer discard prior predictions.
static EPOCH: AtomicU64 = AtomicU64::new(0);
/// Accepted AddCacheSpecification calls observed through map_specs.
static ADDED: AtomicU64 = AtomicU64::new(0);
/// Successful runtime-ID removals seen through runtime_ids.
static REMOVED: AtomicU64 = AtomicU64::new(0);
/// Clean records invalidated on the frame thread, including ancestors.
static DIRTY: Cell<u64> = Cell::new(0);
/// Full invalidations for foreign writers or an unreadable live argument.
static FLUSHED: AtomicU64 = AtomicU64::new(0);
/// One entry per open recursion level.
static OPEN: [Cell<Option<Frame>>; LIMIT] = [const { Cell::new(None) }; LIMIT];
/// Count of open frames.
static DEPTH: Cell<usize> = Cell::new(0);
/// Counters accumulated during this interval of verification.
static TOTAL: Cell<Counts> = Cell::new(Counts::ZERO);
/// Other threads never participate in the comparison.
static OTHER: x4::AtomicU64 = x4::AtomicU64::new(0);

/// The branch as observed up to this point. No bits are shared across threads or written into X4.
#[derive(Clone, Copy, Default)]
struct Frame {
    /// The stub's stack address distinguishes recursive calls from siblings.
    stack: usize,
    /// Gate step on entry.
    tick: u64,
    /// The object and current topology at entry.
    key: Key,
    /// Invalidation epoch at entry.
    epoch: u64,
    /// Was it a valid candidate before traversing its children?
    predicted: bool,
    /// The old walk's verdict so far, independent of the prediction.
    clean: bool,
    /// Direct child edges seen.
    children: u64,
    /// All visits in this subtree including its own root.
    visits: u64,
    /// Avoidable visits accounted for by the maximal clean subtrees seen so far.
    saved: u64,
}

impl Frame {
    /// Count only maximal successful predictions, never their children twice.
    fn include(&mut self, child: Self) {
        self.clean &= child.clean && self.key[0] == child.key[1];
        self.children += 1;
        self.visits += child.visits;
        self.saved += child.saved;
    }

    /// A changed vector length or interrupted loop cannot set a clean bit.
    fn finish(&mut self, current_epoch: u64) {
        self.clean &= self.epoch == current_epoch
            && [4, 6]
                .into_iter()
                .any(|i| self.key[i + 1].checked_sub(self.key[i]) == self.children.checked_mul(8));
        if self.clean && self.predicted {
            self.saved = self.visits;
        }
    }
}

/// Current counter row.
#[derive(Clone, Copy)]
struct Counts {
    /// All observed child visits on the frame thread.
    visits: u64,
    /// Edges for which X4 skips propagation at the loop head.
    clean: u64,
    /// Entire subtrees which passed all current checks.
    below: u64,
    /// Would have skipped on entry.
    predicted: u64,
    /// Predicted skip, but the current walk did work or failed a guard.
    mismatches: u64,
    /// Visits covered by verified, nonoverlapping candidates.
    saved: u64,
    /// Over-depth or otherwise unaccounted visits.
    rejected: u64,
}

impl Counts {
    /// Initial counts at install.
    const ZERO: Self =
        Self { visits: 0, clean: 0, below: 0, predicted: 0, mismatches: 0, saved: 0, rejected: 0 };
}

/// Start a fresh generation on the frame thread. No allocations during the walk.
pub fn begin() -> bool {
    if !gate::on_frame_thread() || !self_check() {
        return false;
    }
    if HISTORY.get().is_none() {
        HISTORY.set(History::allocate());
    }
    DEPTH.set(0);
    TOTAL.set(Counts::ZERO);
    OTHER.store(0, x4::Ordering::Relaxed);
    ADDED.store(0, Relaxed);
    REMOVED.store(0, Relaxed);
    DIRTY.set(0);
    FLUSHED.store(0, Relaxed);
    EPOCH.fetch_add(1, AcqRel);
    HISTORY.get().is_some()
}

/// Fast index only, never a simulation identity.
fn slot(id: u64) -> usize {
    (id.wrapping_mul(0x9e37_79b9_7f4a_7c15) >> 47) as usize
}

/// A match requires the same object and topology in the immediately preceding step.
fn predict(prior: [u64; 11], key: Key, tick: u64, epoch: u64) -> bool {
    prior[0] != 0 && prior[0] == epoch && prior[1].checked_add(1) == Some(tick) && prior[2..10] == key
}

/// Both writer hooks use only the observed parent links. No pointer to a prior X4 object is followed.
/// An incomplete chain cannot authorize a skip. The full walk still tests every prediction.
fn dirty(mut id: u64) {
    let Some(history) = HISTORY.get() else { return };
    let mut counts = TOTAL.get();
    close(history, 0, gate::tick(), &mut counts);
    TOTAL.set(counts);
    for _ in 0..LIMIT {
        if id == 0 {
            return;
        }
        for cell in &OPEN[..DEPTH.get()] {
            if let Some(mut frame) = cell.get()
                && frame.key[2] == id
            {
                frame.clean = false;
                cell.set(Some(frame));
            }
        }
        let pos = slot(id);
        let record = history.at(pos);
        if record[0] == 0 || record[4] != id {
            return;
        }
        history.set_at(pos, [0; 11]);
        DIRTY.bump();
        id = record[10];
    }
    EPOCH.fetch_add(1, AcqRel);
}

/// A foreign thread only changes atomics. Preserve the original caller's error even on a failed ID read.
fn writer(counter: &AtomicU64, id: impl FnOnce() -> Option<u64>) {
    let state = &super::state::STATE;
    if state.installed.load(Acquire) == 0 || state.counting.load(Acquire) != VERIFY {
        return;
    }
    counter.fetch_add(1, Relaxed);
    let error = os::last_error();
    if gate::on_frame_thread()
        && let Some(runtime) = id().filter(|v| *v != 0)
    {
        dirty(runtime);
    } else {
        FLUSHED.fetch_add(1, Relaxed);
        EPOCH.fetch_add(1, AcqRel);
    }
    os::set_last_error(error);
}

/// An accepted AddCacheSpecification is about to run on this object.
pub(crate) fn adding(object: Address) {
    writer(&ADDED, || x4_needs::written_id(object));
}

/// X4 removed the ID. The former object is no longer safe to read.
pub(crate) fn removed(id: u64) {
    writer(&REMOVED, || Some(id));
}

/// Close completed nodes, treating a return to the same stack pointer as the next sibling.
fn close(history: History, stack: usize, tick: u64, counts: &mut Counts) {
    while DEPTH.get() > 0 {
        let top = DEPTH.get() - 1;
        let Some(mut frame) = OPEN[top].get() else {
            counts.rejected += 1;
            DEPTH.set(0);
            EPOCH.fetch_add(1, AcqRel);
            return;
        };
        if frame.tick == tick && frame.stack > stack {
            break;
        }
        DEPTH.set(top);
        frame.finish(EPOCH.load(Acquire));
        counts.below += u64::from(frame.clean);
        counts.predicted += u64::from(frame.predicted);
        counts.mismatches += u64::from(frame.predicted && !frame.clean);
        let mut record = [0; 11];
        if frame.clean {
            record[0] = frame.epoch;
            record[1] = frame.tick;
            record[2..10].copy_from_slice(&frame.key);
            if top > 0
                && let Some(parent) = OPEN[top - 1].get()
            {
                record[10] = parent.key[2];
            }
        }
        history.set_at(slot(frame.key[2]), record);
        if top == 0 {
            counts.saved += frame.saved;
        } else if let Some(mut parent) = OPEN[top - 1].get() {
            parent.include(frame);
            OPEN[top - 1].set(Some(parent));
        }
    }
}

/// Read only the child X4 is about to use, never a pointer from an earlier walk.
fn observe(child: Address, inherited: u32, stack: usize, parent: usize) {
    let Some(history) = HISTORY.get() else { return };
    let tick = gate::tick();
    let mut counts = TOTAL.get();
    close(history, stack, tick, &mut counts);
    let (key, zero, eligible) = x4_needs::snapshot(child, inherited, parent);
    counts.visits += 1;
    counts.clean += u64::from(zero);
    let depth = DEPTH.get();
    if depth < LIMIT {
        let epoch = EPOCH.load(Acquire);
        let predicted = eligible && predict(history.at(slot(key[2])), key, tick, epoch);
        let frame =
            Frame { stack, tick, key, epoch, predicted, clean: eligible, visits: 1, ..Frame::default() };
        OPEN[depth].set(Some(frame));
        DEPTH.set(depth + 1);
    } else {
        counts.rejected += 1;
        EPOCH.fetch_add(1, AcqRel);
    }
    TOTAL.set(counts);
}

/// The preserving stub saves all volatile registers and flags. Leave the thread error word untouched too.
extern "C" fn visit(child: Address, inherited: u32, stack: usize, parent: usize) {
    let error = os::last_error();
    if gate::on_frame_thread() {
        observe(child, inherited, stack, parent);
    } else {
        OTHER.fetch_add(1, x4::Ordering::Relaxed);
    }
    os::set_last_error(error);
}

/// Save the registers, observe the edge, replay X4's two instructions and return to the original OR.
pub fn stub() -> Option<StubBytes<256>> {
    let target = Code::of::<extern "C" fn(Address, u32, usize, usize)>(visit);
    StubBytes::saving(&x4_needs::VERIFY_LOADS, target, Answer::None, Entry::Body, &STOLEN, at(FLAGS_AT))
}

/// The probe calls this only between frames. Flush the last branch before reading the counters.
pub fn status(row: &mut Row<'_>) {
    if !gate::on_frame_thread() {
        row.append_text("mode=verify wrong_thread=1");
        return;
    }
    let mut counts = TOTAL.get();
    if let Some(history) = HISTORY.get() {
        close(history, usize::MAX, 0, &mut counts);
        TOTAL.set(counts);
    }
    row.append_text("mode=verify visits=")
        .append_u64(counts.visits)
        .append_text(" clean=")
        .append_u64(counts.clean)
        .append_text(" below=")
        .append_u64(counts.below)
        .append_text(" predicted=")
        .append_u64(counts.predicted)
        .append_text(" skippable=")
        .append_u64(counts.saved)
        .append_text(" mismatches=")
        .append_u64(counts.mismatches)
        .append_text(" rejected=")
        .append_u64(counts.rejected)
        .append_text(" other=")
        .append_u64(OTHER.load(x4::Ordering::Relaxed))
        .append_text(" adds=")
        .append_u64(ADDED.load(Relaxed))
        .append_text(" removals=")
        .append_u64(REMOVED.load(Relaxed))
        .append_text(" invalidated=")
        .append_u64(DIRTY.get())
        .append_text(" flushed=")
        .append_u64(FLUSHED.load(Relaxed));
}

/// At arm, compare the postorder bit and the nonoverlap count against a flat reference on fixed and
/// random sibling lists. A stale history, a recycled pointer and a changed bank must all miss.
fn self_check() -> bool {
    let mut seed = 11u64;
    for n in 0..256 {
        let mut root = Frame {
            key: [1, 0, 42, 0, 8, 8 + n * 8, 0, 0],
            epoch: 1,
            clean: true,
            visits: 1,
            predicted: true,
            ..Frame::default()
        };
        let mut expected = 0;
        for i in 0..n {
            seed = seed.wrapping_mul(6364136223846793005).wrapping_add(1);
            let clean = n == 1 || (n > 2 && seed >> 60 != 0);
            let mut child = Frame {
                key: [i + 2, 1, 1, 0, 0, 0, 0, 0],
                epoch: 1,
                clean,
                predicted: true,
                visits: 1,
                ..Frame::default()
            };
            child.finish(1);
            root.include(child);
            expected += u64::from(clean);
        }
        root.finish(1);
        if root.clean != (expected == n) || root.saved != expected + u64::from(expected == n) {
            return false;
        }
        let mut record = [1; 11];
        record[2..10].copy_from_slice(&root.key);
        if !predict(record, root.key, 2, 1)
            || predict(record, root.key, 3, 1)
            || predict(record, root.key, 2, 2)
        {
            return false;
        }
        for i in 0..root.key.len() {
            let mut changed = root.key;
            changed[i] ^= 1;
            if predict(record, changed, 2, 1) {
                return false;
            }
        }
    }
    true
}

// Native test entry only, no gate method or state change.
x4::c_api_function!([] x4move test_cache_clean() -> i32 = i32::from(self_check()));
