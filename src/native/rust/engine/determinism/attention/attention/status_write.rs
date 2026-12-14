//! The ATTENTION_ALL status row and a fixture actor's sample row, as C's status builder calls wrote them.
use x4::{Ordering, Row, gate};

use super::state::STATE;
use super::types::Sample;

/// The ATTENTION_ALL row (attention_all_status); calls= and inits= are this tick's: 0 once the tick moved on.
pub fn objects_status(row: &mut Row) {
    let objects = &STATE.objects;
    let fresh = objects.tick.get() == gate::tick();
    row.int("armed", objects.armed.raw());
    row.int("installed", STATE.entry.installed.raw());
    row.u64("frame", gate::tick());
    row.u64("calls", if fresh { objects.frame_calls.get() } else { 0 });
    row.u64("inits", if fresh { objects.frame_inits.get() } else { 0 });
    row.u64("total_calls", objects.calls.get());
    row.u64("total_inits", objects.inits.get());
    row.uint("ids", objects.key_count.get());
    row.u64("unmapped", objects.unmapped_calls.get());
    row.uint("unmapped_ids", objects.unmapped_id_count.get());
    row.u64("first", objects.first_tick.get());
    row.ctext("stage", objects.stage.get());
    row.u64("failures", STATE.failures.load(Ordering::Relaxed));
}

/// A fixture actor's last refresh (gate.attention(actor)).
pub fn sample_status(row: &mut Row, sample: &Sample) {
    row.u64("tick", sample.tick.get());
    row.u64("calls", sample.calls.get());
    row.hex64("time", sample.time.get());
    row.uint("level_before", sample.level_before.get());
    row.uint("level_after", sample.level_after.get());
    row.hex64("due_before", sample.due_before.get());
    row.hex64("due_after", sample.due_after.get());
    row.uint("initialized", sample.initialized.get());
    row.hex64("rng_before", sample.before.get());
    row.hex64("rng_after", sample.after.get());
}
