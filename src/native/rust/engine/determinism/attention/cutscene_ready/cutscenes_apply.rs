//! Each admitted step before the pathing pass: the cutscene manager's active list walked, and X4's own ready
//! event posted for each cutscene 2.0 s of game time after it was first seen (C's cr_before_release,
//! cr_post_ready). Frame thread.
use core::sync::atomic::Ordering;

use x4::data::{cutscene, cutscene_manager, cutscene_ready_event, memory};
use x4::{Address, CText, image};

use super::c_api::{self, LIST_NODE_CUTSCENE};
use super::state::STATE;
use super::types::*;
use super::{rows_log, site_read};

/// Record a failure: the stage says why, the count stops the gate; always false (C's cr_fail).
fn fail(why: CText) -> bool {
    STATE.stage.set(why);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// X4's own ready post for `cutscene`, with the same fields as X4's (C's cr_post_ready).
fn ready_post(manager: Address, cutscene: Address, now: f64) -> bool {
    let event =
        c_api::allocate(cutscene_ready_event::proposed::SIZE as usize, memory::proposed::ALLOCATE_ALIGNMENT);
    if event.is_null() {
        return fail(CText::of(c"alloc"));
    }
    let vtable = image::address_in(STATE.base.get(), cutscene_ready_event::global::VTABLE.rva);
    let id = cutscene.offset(cutscene::ID).read::<i32>().unwrap_or(0);
    let extra = cutscene.offset(cutscene::READY_EXTRA).read::<u64>().unwrap_or(0);
    // memset(event, 0, header): the event header's three words.
    for word in 0..3 {
        event.offset(word * size_of::<u64>()).store_plain(0u64);
    }
    event.store_plain(vtable);
    c_api::string_copy(event.offset(cutscene_ready_event::KEY), cutscene.offset(cutscene::KEY));
    event.offset(cutscene_ready_event::ID).store_plain(id);
    event.offset(cutscene_ready_event::EXTRA).store_plain(extra);
    c_api::post_deferred(manager, event, now);
    cutscene.offset(cutscene::READY_POSTED).store_plain(1u8);
    true
}

/// The table entry of (`cutscene`, `id`), or the first free one before it; None when neither (C's search loop).
fn entry_find(table: &[Seen; TABLE], cutscene: Address, id: i32) -> (Option<usize>, Option<usize>) {
    let mut free = None;
    for (i, entry) in table.iter().enumerate() {
        if entry.cutscene == cutscene && entry.id == id {
            return (Some(i), free);
        }
        if entry.cutscene.is_null() && free.is_none() {
            free = Some(i);
        }
    }
    (None, free)
}

/// The pass over the active list as the simulation left it (C's cr_before_release); false stops with 178.
pub fn cutscenes_apply() -> bool {
    if !STATE.armed.is_set() {
        return true;
    }
    if STATE.failures.load(Ordering::SeqCst) != 0 {
        return false;
    }
    if site_read::site_read() != PATCHED {
        return fail(CText::of(c"site_changed"));
    }
    STATE.frames.bump();
    let manager =
        match image::address_in(STATE.base.get(), cutscene_manager::global::INSTANCE.rva).read::<Address>() {
            Some(manager) if !manager.is_null() => manager,
            _ => return true, // no cutscene manager (menus)
        };
    let mut now = 0.0f64;
    if !c_api::time_now(&mut now) {
        return fail(CText::of(c"time"));
    }
    let sentinel = match manager.offset(cutscene_manager::CUTSCENES).read::<Address>() {
        Some(sentinel) if !sentinel.is_null() => sentinel,
        _ => return fail(CText::of(c"list")),
    };
    let Some(mut node) = sentinel.read::<Address>() else { return fail(CText::of(c"list")) };
    STATE.table.with_mut(|table| table.iter_mut().for_each(|entry| entry.seen = 0));
    let mut steps = 0u32;
    while !node.is_null() && node != sentinel {
        if steps >= LIST_MAX {
            return fail(CText::of(c"node"));
        }
        let cutscene = match node.offset(LIST_NODE_CUTSCENE).read::<Address>() {
            Some(cutscene) if !cutscene.is_null() => cutscene,
            _ => return fail(CText::of(c"node")),
        };
        let Some(id) = cutscene.offset(cutscene::ID).read::<i32>() else { return fail(CText::of(c"node")) };
        let (found, free) = entry_find(&STATE.table.load(), cutscene, id);
        let index = match (found, free) {
            (Some(index), _) => index,
            (None, Some(index)) => {
                STATE.table.set_at(index, Seen { cutscene, id, first: now, seen: 0, posted: 0 });
                STATE.seen.bump();
                index
            }
            (None, None) => return fail(CText::of(c"table_full")),
        };
        let mut entry = STATE.table.at(index);
        entry.seen = 1;
        STATE.table.set_at(index, entry);
        if entry.posted == 0 && now >= entry.first + DELAY_SECONDS {
            if !ready_post(manager, cutscene, now) {
                return false;
            }
            entry.posted = 1;
            STATE.table.set_at(index, entry);
            STATE.posted.bump();
            STATE.last_id.set(u64::from(id as u32));
            STATE.last_tick.set(c_api::issued_tick());
            rows_log::row_log(c_api::issued_tick(), id, cutscene);
        }
        let Some(next) = node.read::<Address>() else { return fail(CText::of(c"node")) };
        node = next;
        steps += 1;
    }
    for i in 0..TABLE {
        let entry = STATE.table.at(i);
        if !entry.cutscene.is_null() && entry.seen == 0 {
            if entry.posted == 0 {
                STATE.dropped.bump(); // stopped before its deadline
            }
            STATE.table.set_at(i, Seen::FREE);
        }
    }
    true
}
