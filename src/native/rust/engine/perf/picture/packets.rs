//! A single producer, the pool's disjoint output ranges and one main-thread reader. The producer
//! always writes a spare bank, never the published one. A slow reader can hold the preceding bank
//! past a whole step. Neither side waits for the other. No bank contains a borrowed address.
use core::sync::atomic::{AtomicBool, AtomicU64, AtomicUsize, Ordering};

use x4::Cell;

use super::geometry::{self, Prepared, Raw, Sample};
use super::stats;

/// Capacity of the existing local display sample.
pub(super) const LIMIT: usize = 4096;
/// Current, spare and potentially one still in use by drawing.
const BANKS: usize = 3;
/// No published bank at startup or between modes.
pub(super) const NONE: usize = BANKS;
/// Acquire this index before attempting a read. Recheck it after acquiring the bank.
static LATEST: AtomicUsize = AtomicUsize::new(NONE);
/// Last consumption, for distinguishing a new picture from repeated presents.
static READ: AtomicU64 = AtomicU64::new(0);

/// Each input survives until all readers are done. The camera has its own work item, index zero.
pub(super) struct Packet<const N: usize = LIMIT> {
    /// A reader or the producer owns the bank. A published bank can also be read by helpers.
    busy: AtomicBool,
    /// The completed source step. Never the step currently being simulated.
    pub tick: Cell<u64>,
    /// The space the camera and objects were copied in.
    pub zone: Cell<u64>,
    /// Count excluding the camera.
    pub count: Cell<usize>,
    /// Copied camera in the zone.
    pub camera: Cell<Raw>,
    /// Same-parent objects in source order.
    pub objects: Cell<[Sample; N]>,
    /// View prepared by the first helper range.
    pub view: Cell<Option<Prepared>>,
    /// One model-view transform and marker ray per object.
    pub scene: Cell<[Option<Prepared>; N]>,
    /// Any invalid transform rejects the packet at the join.
    pub failed: AtomicBool,
}

impl<const N: usize> Packet<N> {
    /// Allocate the fixed storage at compile time, with no frame published.
    const fn new() -> Self {
        Self {
            busy: AtomicBool::new(false),
            tick: Cell::new(0),
            zone: Cell::new(0),
            count: Cell::new(0),
            camera: Cell::new([0.0; 16]),
            objects: Cell::new([Sample::EMPTY; N]),
            view: Cell::new(None),
            scene: Cell::new([None; N]),
            failed: AtomicBool::new(false),
        }
    }
}

/// The storage is static so no render-time allocation or reclamation is needed.
pub(super) static DATA: [Packet; BANKS] = [const { Packet::new() }; BANKS];

/// Clear only the published reference. A reader that already acquired its bank may finish.
pub(super) fn clear() {
    LATEST.store(NONE, Ordering::Release);
    READ.store(0, Ordering::Relaxed);
}

/// Main and producer use the same exclusion on a bank, including after a stale index read.
fn acquire<const N: usize>(bank: &Packet<N>) -> bool {
    bank.busy.compare_exchange(false, true, Ordering::Acquire, Ordering::Relaxed).is_ok()
}

/// Reserve a different output before sealing a new generation.
pub(super) fn reserve() -> Option<(usize, usize)> {
    let prior = LATEST.load(Ordering::Acquire);
    let index = (0..BANKS).find(|&i| i != prior && acquire(&DATA[i]))?;
    DATA[index].failed.store(false, Ordering::Relaxed);
    Some((index, prior))
}

/// Release the producer claim after joining every stripe, or cancel an unsubmitted packet.
pub(super) fn release(index: usize, publish: bool) {
    if publish {
        LATEST.store(index, Ordering::Release);
    }
    DATA[index].busy.store(false, Ordering::Release);
}

/// The shared stage guarantees non-overlapping destination ranges and a single join.
pub(super) fn prepare(index: usize, prior: usize, first: usize, end: usize) {
    let reused = stripe(&DATA[index], DATA.get(prior), first, end);
    if reused != 0 {
        stats::REUSED.fetch_add(reused, Ordering::Relaxed);
    }
}

/// Reading the published bank is safe even during main's read. It stays immutable until
/// this batch has joined. A permutation is a miss, never a match.
fn stripe<const N: usize>(out: &Packet<N>, old: Option<&Packet<N>>, first: usize, end: usize) -> u64 {
    let camera = out.camera.get();
    let Some(view) = geometry::camera(&camera) else {
        out.failed.store(true, Ordering::Relaxed);
        return 0;
    };
    if first == 0 {
        out.view.set(Some(view));
    }
    let previous = old.filter(|p| p.zone.get() == out.zone.get() && geometry::equal(camera, p.camera.get()));
    let mut reused = 0;
    for ordinal in first.max(1)..end {
        let i = ordinal - 1;
        let sample = out.objects.at(i);
        let cached = previous
            .filter(|p| i < p.count.get() && sample.unchanged(p.objects.at(i)))
            .and_then(|p| p.scene.at(i));
        let result = cached.or_else(|| geometry::project(&sample.pose, &view));
        if result.is_none() {
            out.failed.store(true, Ordering::Relaxed);
            return 0;
        }
        reused += u64::from(cached.is_some());
        out.scene.set_at(i, result);
    }
    reused
}

/// A short last stripe may finish first. Test that a changed ID or camera defeats reuse and
/// that an incomplete or singular sample cannot be published. This never touches the live banks.
pub(super) fn selftest() -> bool {
    let old = Packet::<33>::new();
    let next = Packet::<33>::new();
    let mut pose = [0.0; 16];
    pose[4] = 1.0;
    pose[9] = 1.0;
    pose[14] = 1.0;
    for bank in [&old, &next] {
        bank.camera.set(pose);
        bank.count.set(33);
        for i in 0..33 {
            let mut item = Sample { id: i as u64 + 1, pose };
            item.pose[0] = i as f32;
            bank.objects.set_at(i, item);
        }
    }
    stripe(&old, None, 0, 34);
    next.objects.set_at(1, Sample { id: 55, pose });
    let hits = stripe(&next, Some(&old), 32, 34) + stripe(&next, Some(&old), 0, 32);
    if hits != 32 || next.view.get().is_none() || !acquire(&old) || acquire(&old) {
        return false;
    }
    for i in 0..33 {
        let expected = if i == 1 { 0.0 } else { i as f64 };
        if next.scene.at(i).is_none_or(|v| v.range != expected) {
            return false;
        }
    }
    next.zone.set(1);
    if stripe(&next, Some(&old), 0, 34) != 0 {
        return false;
    }
    next.zone.set(0);
    pose[0] = 12.0;
    next.camera.set(pose);
    if stripe(&next, Some(&old), 0, 34) != 0 || next.scene.at(0).is_none_or(|v| v.range != 12.0) {
        return false;
    }
    next.camera.set([0.0; 16]);
    stripe(&next, Some(&old), 0, 34);
    next.failed.load(Ordering::Relaxed)
}

/// Read the newest finished packet from the presentation thread. Stage one only consumes a HUD
/// sample and the view for coverage. The game's full renderer continues to own the actual draw.
pub(super) fn receive() {
    let index = LATEST.load(Ordering::Acquire);
    let Some(p) = DATA.get(index) else { return };
    if !acquire(p) {
        return;
    }
    if LATEST.load(Ordering::Acquire) == index {
        let tick = p.tick.get();
        let count = p.count.get();
        let valid = p.view.get().is_some()
            && (count == 0 || p.scene.at(count - 1).is_some_and(|item| item.range.is_finite()));
        if !valid || tick == 0 {
            stats::MISMATCH.fetch_add(1, Ordering::Relaxed);
        } else if READ.swap(tick, Ordering::Relaxed) != tick {
            stats::RECEIVED.fetch_add(1, Ordering::Relaxed);
        }
    }
    p.busy.store(false, Ordering::Release);
}
