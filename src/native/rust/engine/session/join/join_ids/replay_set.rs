//! The replay: objects the join save leaves out (the slots' virtual players) are rebuilt after the admission with
//! the session's IDs. Under X4's map lock the n named slots, free below the shared head, are relinked as the
//! replay's private list; the calling thread's next n shared allocations take them in order (the kept C
//! join_ids_assign_replay counts them into the state); the end says whether exactly those n were taken.
use x4::data::{id_registry, universe_id};
use x4::sync::X4Lock;
use x4::{Address, Ordering};

use super::c_api::{
    map_of_ids, mode_is_set, replay_list_clear, replay_list_set, slot_generation, slot_used, slot_word,
};
use super::state::{REPLAY_MAX, STATE};

/// A runtime ID's slot (C's `(uint32_t)id & 0x1ffffff`).
fn slot_of(id: u64) -> u32 {
    (id as u32) & universe_id::INDEX_MASK
}

/// Whether an ID has bits above the generation (C's `id >> 41`).
fn has_high_bits(id: u64) -> bool {
    id >> universe_id::proposed::BITS != 0
}

/// A runtime ID's generation (C's `(uint32_t)(id >> 25)`).
fn generation_of(id: u64) -> u32 {
    (id >> universe_id::proposed::GENERATION_SHIFT) as u32
}

/// C's join_ids_replay: sets up the replay of `ids` for this thread; false when refused (None: a NULL list or more
/// than REPLAY_MAX IDs; a replay on, no IDs, runtime IDs not in set mode, no map, a slot not free below the head).
pub fn replay_start(ids: Option<&[u64]>) -> bool {
    let Some(ids) = ids else { return false };
    if STATE.replay_on.load(Ordering::SeqCst) != 0
        || ids.is_empty()
        || ids.len() > REPLAY_MAX
        || !mode_is_set()
    {
        return false;
    }
    let map = map_of_ids();
    if map.is_null() {
        return false;
    }
    X4Lock::at(map.offset(id_registry::proposed::LOCK)).plain(|| {
        let ok = slots_free_for(map, ids);
        if ok {
            list_take(map, ids);
            STATE.replays.fetch_add(1, Ordering::SeqCst);
        } else {
            STATE.replay_failures.fetch_add(1, Ordering::SeqCst);
        }
        ok
    })
}

/// Whether every named slot is free below the shared head with the ID's generation, each named once (C's checks
/// in C's order; the head 0 refuses all).
fn slots_free_for(map: Address, ids: &[u64]) -> bool {
    let head = map.offset(id_registry::proposed::HEAD).load_plain::<u32>();
    let mut ok = head != 0;
    for (i, &id) in ids.iter().enumerate() {
        if !ok {
            break;
        }
        let slot = slot_of(id);
        ok = slot != 0
            && !has_high_bits(id)
            && slot < head
            && !slot_word(map, slot).is_null()
            && !slot_used(map, slot)
            && slot_generation(map, slot) == generation_of(id);
        for &earlier in &ids[..i] {
            if !ok {
                break;
            }
            ok = slot_of(earlier) != slot;
        }
    }
    ok
}

/// The named slots relinked in order as the replay's list (prev | next << 32 words), the IDs kept, the counters
/// reset, this thread recorded, and the replay on (C's order).
fn list_take(map: Address, ids: &[u64]) {
    let n = ids.len();
    for (i, &id) in ids.iter().enumerate() {
        let prev = if i > 0 { slot_of(ids[i - 1]) } else { 0 };
        let next = if i + 1 < n { slot_of(ids[i + 1]) } else { 0 };
        slot_word(map, slot_of(id)).store_plain::<u64>(u64::from(prev) | (u64::from(next) << 32));
        STATE.replay_ids.set_at(i, id);
    }
    replay_list_set(slot_of(ids[0]), slot_of(ids[n - 1]), n as u32);
    STATE.replay_n.set(n as u32);
    STATE.replay_done.set(0);
    STATE.replay_other.set(0);
    STATE.replay_wrong.set(0);
    STATE.replay_thread.set(x4::os::thread_id());
    STATE.replay_on.swap(1, Ordering::SeqCst);
}

/// C's join_ids_replay_end: false when no replay was on; else whether exactly the n named IDs were taken and nothing
/// else (a miss counts as a failure); the list is cleared and the thread forgotten.
pub fn replay_end() -> bool {
    if STATE.replay_on.swap(0, Ordering::SeqCst) == 0 {
        return false;
    }
    let ok = STATE.replay_done.get() == STATE.replay_n.get()
        && STATE.replay_other.get() == 0
        && STATE.replay_wrong.get() == 0;
    if !ok {
        STATE.replay_failures.fetch_add(1, Ordering::SeqCst);
    }
    replay_list_clear();
    STATE.replay_thread.set(0);
    ok
}
