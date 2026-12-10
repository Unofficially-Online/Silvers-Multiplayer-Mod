//! The ACTOR_RNG_ML status row (C's ship_ml_status) and a fixture ship's SHIP row (C's lua_ship).
use x4::{Ordering, Row};

use super::slots_install::ml_owned;
use super::state::STATE;

/// installed= slots= calls= keyed= fixture= native= owned=.
pub fn ml_status_write(row: &mut Row<'_>) {
    row.int("installed", STATE.ml_installed.get());
    row.uint("slots", STATE.ml_slots.get());
    row.i64("calls", STATE.ml_calls.load(Ordering::SeqCst));
    row.i64("keyed", STATE.ml_keyed.load(Ordering::SeqCst));
    row.i64("fixture", STATE.ml_fixture.load(Ordering::SeqCst));
    row.i64("native", STATE.ml_native.load(Ordering::SeqCst));
    row.int("owned", i32::from(ml_owned()));
}

/// tick= calls= rng_before= rng_after= of fixture slot `slot` (0-based).
pub fn sample_write(slot: usize, row: &mut Row<'_>) {
    let sample = &STATE.samples[slot];
    row.u64("tick", sample.tick.get());
    row.u64("calls", sample.calls.get());
    row.hex64("rng_before", sample.rng_before.get());
    row.hex64("rng_after", sample.rng_after.get());
}
