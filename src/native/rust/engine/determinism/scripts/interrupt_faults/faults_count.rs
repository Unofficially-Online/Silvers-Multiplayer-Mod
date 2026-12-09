//! Recording a fault.
use core::sync::atomic::Ordering::SeqCst;

use x4::gate;

use super::state::STATE;
use super::{RING, ROWS_PER_SITE, Site, c_api};

/// Count a fault of `site`; the first rows of each site are kept with their details. `script` is read only when a row is kept, as C does.
pub fn fault<'a>(site: Site, actor: u32, pc: u64, depth: u32, script: impl FnOnce() -> Option<&'a [u8]>) {
    let seen = STATE.counts[site.value() as usize].fetch_add(1, SeqCst) + 1;
    STATE.total.fetch_add(1, SeqCst);
    if c_api::interrupt_seeded() != 0 {
        c_api::count_interrupt_failure();
    }
    if seen > i64::from(ROWS_PER_SITE) {
        return;
    }
    let index = STATE.rows.fetch_add(1, SeqCst);
    if index >= RING as i64 {
        return;
    }
    let row = &STATE.ring[index as usize];
    row.tick.set(gate::tick());
    row.pc.set(pc);
    row.site.set(site.value());
    row.actor.set(actor);
    row.depth.set(depth);
    let mut name = [0u8; 96];
    if let Some(script) = script() {
        let kept = script.len().min(name.len() - 1);
        name[..kept].copy_from_slice(&script[..kept]);
    }
    row.script.set(name);
    row.ready.swap(index + 1, SeqCst);
}

/// Forget everything (tests only).
pub fn reset() {
    for count in &STATE.counts {
        count.store(0, SeqCst);
    }
    for row in &STATE.ring {
        row.ready.store(0, SeqCst);
        row.tick.set(0);
        row.pc.set(0);
        row.site.set(0);
        row.actor.set(0);
        row.depth.set(0);
        row.script.set([0; 96]);
    }
    STATE.rows.store(0, SeqCst);
    STATE.total.store(0, SeqCst);
    STATE.interrupt_dropped.set(0);
    STATE.step_dropped.set(0);
    STATE.nested_action_dropped.set(0);
    STATE.npc_action_dropped.set(0);
}
