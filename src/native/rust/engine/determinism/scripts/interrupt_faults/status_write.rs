//! The status row and the fault rows.
use core::sync::atomic::Ordering::SeqCst;

use x4::Row;

use super::state::STATE;
use super::{NAMES, RING, SITES, c_api};

/// INTERRUPT_FAULTS: faults=<n> dropped=<interrupt>/<step>/<action>/<npc> rows=<n> play_mode=<n> sites=<name:n,..>.
pub fn status(row: &mut Row<'_>) {
    row.i64("faults", STATE.total.load(SeqCst));
    row.key("dropped");
    row.append_u64(STATE.interrupt_dropped.get());
    row.append_text("/");
    row.append_u64(STATE.step_dropped.get());
    row.append_text("/");
    row.append_u64(STATE.nested_action_dropped.get());
    row.append_text("/");
    row.append_u64(STATE.npc_action_dropped.get());
    row.i64("rows", STATE.rows.load(SeqCst));
    row.int("play_mode", c_api::gate_play_mode());
    row.key("sites");
    let mut any = false;
    for (counter, name) in STATE.counts.iter().zip(NAMES) {
        let count = counter.load(SeqCst);
        if count == 0 {
            continue;
        }
        row.append_text(if any { "," } else { "" });
        row.append_text(name);
        row.append_text(":");
        row.append_i64(count);
        any = true;
    }
    if !any {
        row.append_text("-");
    }
}

/// Whether fault `index` of the ring is complete (what C checks before it starts the row).
pub fn is_ready(index: u64) -> bool {
    index < RING as u64 && STATE.ring[index as usize].ready.load(SeqCst) == index as i64 + 1
}

/// One kept fault: index, tick, site, actor, pc, depth, script. Nothing when it is not complete yet.
pub fn row(index: u64, row: &mut Row<'_>) -> bool {
    if index >= RING as u64 {
        return false;
    }
    let fault = &STATE.ring[index as usize];
    if fault.ready.load(SeqCst) != index as i64 + 1 {
        return false;
    }
    let site = fault.site.get() as usize;
    row.u64("index", index);
    row.u64("tick", fault.tick.get());
    row.text("site", NAMES[if site < SITES { site } else { 0 }]);
    row.uint("actor", fault.actor.get());
    row.u64("pc", fault.pc.get());
    row.uint("depth", fault.depth.get());
    let script = fault.script.get();
    if script[0] != 0 {
        row.chars("script", &script);
    } else {
        row.text("script", "-");
    }
    true
}
