//! Native fixture only (x4bgnd_test_background_pool, called by a test program, never in a session). Exercise the
//! actual workers with synthetic records and compare to serial results. No engine storage, game callbacks or
//! timing assumptions.
use core::sync::atomic::{AtomicU64, Ordering::Relaxed};

use super::{Batch, KINDS, Source, pool};

/// Non-divisible sizes and different fixed grains, including a single short chunk.
const LENGTH: [usize; KINDS] = [517, 101, 7, 42, 65];
/// Independent chunk widths.
const WIDTH: [usize; KINDS] = [256, 11, 8, 3, 32];
/// Captured generation, read by the workers only after all freezes.
static SEALED: [AtomicU64; KINDS] = [const { AtomicU64::new(0) }; KINDS];
/// A duplicate write changes the value. Untouched tails must remain zero.
static RESULT: [[AtomicU64; 520]; KINDS] = [const { [const { AtomicU64::new(0) }; 520] }; KINDS];
/// Decimal sequence of publications and final serial callback.
static ORDER: AtomicU64 = AtomicU64::new(0);
/// Five ordered applications, then the serial callback.
const EXPECTED: u64 = 123_456;
/// Bad ranges or values fail the fixture after joining every worker.
static ERRORS: AtomicU64 = AtomicU64::new(0);

/// Fixed ragged tails, an empty generation and a repeatable spread of lengths.
fn size(kind: usize, tick: u64) -> usize {
    match tick {
        1 | 33 => LENGTH[kind],
        2 => 0,
        _ => {
            let seed = tick * 31 + kind as u64;
            (seed.wrapping_mul(6_364_136_223_846_793_005) >> 32) as usize % (RESULT[kind].len() + 1)
        }
    }
}

/// Establish the snapshot and clear the destination.
fn freeze<const I: usize>(tick: u64) -> usize {
    SEALED[I].store(tick, Relaxed);
    for value in &RESULT[I] {
        value.store(0, Relaxed);
    }
    size(I, tick)
}

/// Every helper requires the entire generation to be frozen, even on its first chunk.
fn run<const I: usize>(first: usize, end: usize) {
    let tick = SEALED[I].load(Relaxed);
    if !first.is_multiple_of(WIDTH[I])
        || end != (first + WIDTH[I]).min(size(I, tick))
        || first >= end
        || SEALED.iter().any(|word| word.load(Relaxed) != tick)
    {
        ERRORS.fetch_add(1, Relaxed);
        return;
    }
    for (index, word) in RESULT[I].iter().enumerate().take(end).skip(first) {
        word.fetch_add(tick + index as u64, Relaxed);
    }
}

/// Compare an entire result buffer, including the untouched tail.
fn correct(kind: usize, tick: u64) -> bool {
    RESULT[kind].iter().enumerate().all(|(index, word)| {
        let expected = if index < size(kind, tick) { tick + index as u64 } else { 0 };
        word.load(Relaxed) == expected
    })
}

/// Check all records against the serial formula before recording the apply order.
fn apply<const I: usize>(tick: u64, _: u64, _: u64) {
    if !correct(I, tick) {
        ERRORS.fetch_add(1, Relaxed);
    }
    ORDER.store(10 * ORDER.load(Relaxed) + I as u64 + 1, Relaxed);
}

/// Movement's coupled phase must see the picture packet published too.
fn serial(_: u64) {
    ORDER.store(10 * ORDER.load(Relaxed) + 6, Relaxed);
}

/// Each fixture owner has an independent grain, captured count and result array.
fn source<const I: usize>() -> Option<Source> {
    Some(Source {
        width: WIDTH[I],
        freeze: freeze::<I>,
        run: run::<I>,
        apply: apply::<I>,
        serial: (I == 3).then_some(serial),
    })
}

/// Use the same complete set of sources for normal and shutdown generations.
fn sources() -> [Option<Source>; KINDS] {
    [source::<0>(), source::<1>(), source::<2>(), source::<3>(), source::<4>()]
}

/// Reject the wrong generation and a missing range before any apply.
fn generation(tick: u64) -> bool {
    ORDER.store(0, Relaxed);
    let sources = sources();
    let batch = Batch::freeze(tick, sources);
    let mut costs = [pool::Cost::default(); KINDS];
    if batch.has_work() {
        if !pool::submit(batch) || pool::submit(Batch::EMPTY) || !pool::join() {
            return false;
        }
        costs = pool::costs();
    }
    if !batch.complete(tick, &costs) || batch.complete(tick + 1, &costs) || ORDER.load(Relaxed) != 0 {
        return false;
    }
    costs[1].chunks += 1;
    if batch.complete(tick, &costs) {
        return false;
    }
    costs[1].chunks -= 1;
    batch.apply(sources, 0, &costs);
    ERRORS.load(Relaxed) == 0 && ORDER.load(Relaxed) == EXPECTED
}

/// Default worker count: min(7, CPUs / 2 - 1), at least one.
pub(super) fn workers_table() -> bool {
    [(1, 1), (2, 1), (4, 1), (6, 2), (8, 3), (12, 5), (16, 7), (32, 7), (64, 7)]
        .into_iter()
        .all(|(cpus, want)| super::default_workers(cpus) == want)
}

/// Repeatedly reuse an unequal number of actual helpers, then drain an outstanding batch at stop. Only with no
/// stage armed (the pool is the stage's).
pub(super) fn selftest() -> bool {
    if !workers_table() || pool::size() != 0 {
        return false;
    }
    ERRORS.store(0, Relaxed);
    for workers in [1, 3, 7] {
        if !pool::start(workers) {
            return false;
        }
        let ok = (1..=32).all(generation) && pool::submit(Batch::freeze(33, sources()));
        if !pool::stop() || !ok || !pool::stop() {
            return false;
        }
        let drained = (0..KINDS).all(|i| correct(i, 33));
        if !drained || ERRORS.load(Relaxed) != 0 || ORDER.load(Relaxed) != EXPECTED {
            return false;
        }
    }
    true
}

x4::c_api_function!([] x4bgnd test_background_pool() -> i32 = i32::from(selftest()));
