//! X4's subtitle picker, ours: the same walk and choices, but a line this client started muted is left out, so a
//! line it does not hear is not shown either. The set of lines and their timers stay X4's.
use core::sync::atomic::Ordering;

use x4::Address;
use x4::data::{entity_speak_data as speak, speak_data_set_node as node};
use x4::image;

use super::state::STATE;
use super::types::{STARTED, WALK_STEPS};

/// The table entry of a speak data (C: spl_started_at).
fn started_at(data: Address) -> usize {
    let p = data.value();
    ((p >> 4) ^ (p >> 12)) % STARTED
}

/// A speak data's start here: muted by us or not (C: spl_started_note).
pub fn started_note(data: Address, muted: bool) {
    if data.is_null() {
        return;
    }
    let entry = &STATE.subtitles.started[started_at(data)];
    entry.data.set(data);
    entry.muted.set(i32::from(muted));
}

/// The speak data's last start here was muted (C: spl_started_muted).
fn started_muted(data: Address) -> bool {
    let entry = &STATE.subtitles.started[started_at(data)];
    entry.data.get() == data && entry.muted.get() != 0
}

/// The set's in-order step from `at` (X4's own: right then leftmost, else up while coming from the right).
pub fn set_next(at: Address) -> Address {
    let right: Address = at.offset(node::proposed::RIGHT).load_plain();
    if !right.is_null() {
        let mut next = right;
        loop {
            let left: Address = next.offset(node::proposed::LEFT).load_plain();
            if left.is_null() {
                return next;
            }
            next = left;
        }
    }
    let mut child = at;
    let mut next: Address = at.load_plain(); // +0: the parent
    for _ in 0..super::types::CLIMB_STEPS {
        if next.is_null() || next.offset(node::proposed::LEFT).load_plain::<Address>() == child {
            break;
        }
        child = next;
        next = next.load_plain();
    }
    next
}

/// X4's picker over the set from `begin` to `end` with the one rule more when `filter` (C: spl_pick_in).
pub fn pick_in(begin: Address, end: Address, filter: bool) -> Address {
    let mut at = begin;
    let mut best = Address::new(0);
    let mut steps = 0;
    while !at.is_null() && at != end && steps < WALK_STEPS {
        let data: Address = at.offset(node::proposed::VALUE).load_plain();
        let state: u32 = data.offset(speak::STATE).load_plain();
        // the mask covers the states 0..7; the hidden byte is read only outside the state it does not count in
        let skipped = state <= 7 && (speak::proposed::SUBTITLE_SKIPPED_STATES >> state) & 1 != 0;
        if !skipped
            && (state == speak::proposed::SUBTITLE_HIDDEN_IGNORED_STATE
                || data.offset(speak::proposed::SUBTITLE_HIDDEN).load_plain::<u8>() == 0)
        {
            if filter && started_muted(data) {
                STATE.subtitles.pick_hidden.fetch_add(1, Ordering::SeqCst);
            } else {
                if data.offset(speak::proposed::NPC_TO_NPC).load_plain::<u8>() == 0 {
                    return data;
                }
                if data.offset(speak::SUBTITLE_WAITING).load_plain::<u8>() == 0
                    && (best.is_null()
                        || data.offset(speak::PRIORITY).load_plain::<i32>()
                            > best.offset(speak::PRIORITY).load_plain::<i32>())
                {
                    best = data;
                }
            }
        }
        at = set_next(at);
        steps += 1;
    }
    best
}

/// The picker X4 calls (through the slots' near page): X4's set, filtered on the UI thread while armed
/// (C: spl_pick).
pub fn pick() -> Address {
    let begin = image::load_global(&speak::global::SET_FIRST);
    let end = image::address(speak::global::SET.rva);
    let filter = STATE.answer.armed.get() != 0 && x4::gate::active() && x4::gate::on_frame_thread();
    pick_in(begin, end, filter)
}
