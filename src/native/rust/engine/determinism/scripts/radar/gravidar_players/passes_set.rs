//! The pass's list set at the kick and cleared after the radar join (C's gplay_kick, gplay_done).
use core::sync::atomic::{Ordering, fence};

use x4::{Address, gate};

use super::c_api::overlap_wait_us;
use super::sectors_find::find_indices;
use super::state::STATE;
use super::types::MAX;

/// At the 'shadow' publish, on the MoveWorker: the other players' sector indices listed for this pass (none on the
/// measurement's off ticks), published by the count last.
pub fn set_kick(worker: Address) {
    if !STATE.installed.is_set() {
        return;
    }
    let table = &STATE.table;
    table.count.store(0, Ordering::SeqCst);
    let mut index = [0u64; MAX];
    let (mut n, own) = find_indices(worker, &mut index, true);
    for (i, &at) in index.iter().enumerate().take(n) {
        table.index.set_at(i, at);
    }
    // native_gate_gravidar_players_test = N (a measurement; every client alike): on for N ticks, off for N.
    let every = u64::from(STATE.every.get());
    if every != 0 && (gate::tick() / every) & 1 != 0 {
        n = 0;
    }
    table.own.set(own);
    table.pos.store(0, Ordering::SeqCst);
    fence(Ordering::SeqCst);
    table.count.store(n as u32, Ordering::SeqCst);
    STATE.passes.bump();
    STATE.extra.set(STATE.extra.get().wrapping_add(n as u64));
    STATE.last.set(n as u32);
}

/// After the radar join, on the MoveWorker: its wait counted by whether the pass had extra sectors; nothing listed.
pub fn set_done() {
    let on = usize::from(STATE.table.count.load(Ordering::SeqCst) != 0);
    STATE.wait_us.set_at(on, STATE.wait_us.at(on).wrapping_add(overlap_wait_us()));
    STATE.wait_n.set_at(on, STATE.wait_n.at(on).wrapping_add(1));
    STATE.table.count.store(0, Ordering::SeqCst);
}
