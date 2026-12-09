//! The SPEECH_CLOCK row: armed, set, the set's tick, the clock before and now (bits), the stage, failures.
use core::sync::atomic::Ordering::SeqCst;

use x4::Row;

use super::clock_read::read;
use super::state::STATE;

/// armed= set= set_tick= before=<hex64> clock=<hex64> stage= failures= (C: sclock_status).
pub fn status(row: &mut Row) {
    let now = read();
    row.int("armed", STATE.armed.raw());
    row.int("set", STATE.set.raw());
    row.u64("set_tick", STATE.set_tick.get());
    row.hex64("before", STATE.before_bits.get());
    row.hex64("clock", now.to_bits());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(SeqCst));
}
