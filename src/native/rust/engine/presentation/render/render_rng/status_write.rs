//! The RENDER_RNG_SPLIT row, written as C's status calls wrote it (C's render_rng_status).
use x4::{Ordering, Row};

use super::state::STATE;
use super::types::Mode;

/// "mode= armed= installed= frame= calls= frame_calls= steps= frame_steps= unknown= ids= frame_ids= foreign= entry=
/// exit= render= restored= stage= failures=".
pub fn status(row: &mut Row<'_>) {
    let mode = STATE.mode.get();
    let name = if mode == Mode::SPLIT {
        "split"
    } else if mode == Mode::OBSERVE {
        "observe"
    } else {
        "off"
    };
    row.text("mode", name);
    row.int("armed", STATE.active.load(Ordering::SeqCst));
    row.int("installed", STATE.installed.get());
    let frame = STATE.frame.get();
    row.u64("frame", if frame == u64::MAX { 0 } else { frame });
    row.u64("calls", STATE.calls.get());
    row.u64("frame_calls", STATE.frame_calls.get());
    row.u64("steps", STATE.steps.get());
    row.u64("frame_steps", STATE.frame_steps.get());
    row.u64("unknown", STATE.unknown.get());
    row.u64("ids", STATE.ids.get());
    row.u64("frame_ids", STATE.frame_ids.get());
    row.u64("foreign", STATE.foreign.get());
    row.hex64("entry", STATE.entry.get());
    row.hex64("exit", STATE.exit.get());
    row.hex64("render", STATE.word.get());
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
}
