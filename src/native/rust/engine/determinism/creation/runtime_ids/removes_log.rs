//! Saved objects' removals (native_gate_runtime_ids_removes, diagnostic): one row per Remove of an object with a
//! saved ID after the seal, in a ring the UI thread reads; writers take one slot each.
use x4::{Address, Ordering};

use super::c_api;
use super::frames_read::frames_of;
use super::state::STATE;
use super::types::{FRAMES, REMOVE_RING, STACK};

/// Note the removal of `id` (C's rid_remove_note).
pub fn note(id: u64, caller: Address) {
    let seq = STATE.remove_seq.fetch_add(1, Ordering::SeqCst).wrapping_add(1) as u32;
    let saved = c_api::world_identity_lookup(id);
    if saved == 0 {
        return;
    }
    let mut frames = [0u32; STACK];
    let count = frames_of(caller, &mut frames);
    let thread = x4::os::thread_id();
    let index = STATE.remove_rows.fetch_add(1, Ordering::SeqCst);
    let r = &STATE.remove_ring[(index as u64 % REMOVE_RING as u64) as usize];
    r.tick.set(STATE.remove_tick.get());
    r.saved.set(saved);
    r.seq.set(seq);
    r.count.set(count as u32);
    r.thread.set(if thread == c_api::ui_thread() {
        0
    } else if thread == c_api::main_thread() {
        1
    } else {
        2
    });
    let mut kept = [0u32; FRAMES];
    let n = count.min(FRAMES);
    kept[..n].copy_from_slice(&frames[..n]);
    r.frames.set(kept);
}

/// The gate boundary: the tick the next removals belong to, their sequence from 0 (C's rid_remove_frame).
pub fn frame(tick: u64) {
    STATE.remove_tick.set(tick);
    STATE.remove_seq.swap(0, Ordering::SeqCst);
}
