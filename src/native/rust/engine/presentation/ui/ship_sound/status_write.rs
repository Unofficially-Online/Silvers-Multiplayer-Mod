//! The SHIP_SOUND_RNG row: mode, the admitted step's counts, the totals, the stage.
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::{MODE_OBSERVE, MODE_SPLIT};

/// mode= installed= frame= calls= drew= draws= total_calls= total_drew= total_draws= unknown= foreign= restored=
/// stage= failures= (C: ss_status).
pub fn status(row: &mut Row) {
    let tick = STATE.tick.get();
    let fresh = tick == x4::gate::tick();
    let mode = STATE.mode.get();
    row.text(
        "mode",
        if mode == MODE_SPLIT {
            "split"
        } else if mode == MODE_OBSERVE {
            "observe"
        } else {
            "off"
        },
    );
    row.int("installed", STATE.installed.get());
    row.u64("frame", if tick == u64::MAX { 0 } else { tick });
    row.u64("calls", if fresh { STATE.frame_calls.get() } else { 0 });
    row.u64("drew", if fresh { STATE.frame_drew.get() } else { 0 });
    row.u64("draws", if fresh { STATE.frame_draws.get() } else { 0 });
    row.i64("total_calls", STATE.calls.load(Ordering::SeqCst));
    row.i64("total_drew", STATE.drew.load(Ordering::SeqCst));
    row.i64("total_draws", STATE.draws.load(Ordering::SeqCst));
    row.i64("unknown", STATE.unknown.load(Ordering::SeqCst));
    row.i64("foreign", STATE.foreign.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
