//! One comm line at a time, per player. A request to speak first ends one other line in progress: X4 takes the
//! first in a tree ordered by heap addresses (each client's own); here the requesting player's line with the
//! lowest portable key ends, the same on every client, and another player's line goes on. X4's first walk refuses
//! a request while a line of higher priority runs: here only the requesting player's lines meet that compare.
use core::ffi::c_int;
use core::sync::atomic::Ordering;

use x4::c::Opaque;
use x4::data::{entity_speak_data as speak, speak_data_set_node as node, speak_line};
use x4::{Address, image};

use super::c_api;
use super::rows_write::{data_speaker, entry, row};
use super::speakers_find::speaker_owner;
use super::state::STATE;
use super::subtitles_filter::set_next;
use super::types::{ROW_CUT, WALK_STEPS};

/// X4's acceptance of a line in its walk: not the request's own, not between NPCs, a state, its line index inside
/// its lines (C: spl_cut_accepts).
pub fn accepts(data: Address, request: Address) -> bool {
    if data.is_null()
        || data == request
        || data.offset(speak::proposed::NPC_TO_NPC).load_plain::<u8>() != 0
        || data.offset(speak::STATE).load_plain::<u32>() == 0
    {
        return false;
    }
    let begin: usize = data.offset(speak::LINES).load_plain();
    let end: usize = data.offset(speak::LINES + core::mem::size_of::<usize>()).load_plain();
    end >= begin
        && u64::from(data.offset(speak::LINE_INDEX).load_plain::<u32>())
            < ((end - begin) / speak_line::SIZE as usize) as u64
}

/// The cut's row: the request's speak data, the line X4's walk met, the line chosen, the candidates (C: spl_cut_row).
fn cut_row(request: Address, first: Address, chosen: Address, all: u32, same: u32) {
    let at = row(ROW_CUT, request, Address::new(0), STATE.lines.request_owner.get(), -1);
    let row = entry(at);
    row.first.set(data_speaker(first));
    row.chosen.set(data_speaker(chosen));
    row.all.set(all);
    row.same.set(same);
}

/// The cut X4's request calls for the line its walk met: the requesting player's line with the lowest key ends
/// instead; with none of that player's, nothing ends (1) (C: spl_cut).
pub fn cut(first: Opaque, priority: c_int) -> u8 {
    let cuts = &STATE.cuts;
    let x4_cut = cuts.cut_original.get().unwrap_or_else(c_api::cut_function);
    let request = Address::new(STATE.lines.request_data.get().value());
    if STATE.answer.armed.get() == 0
        || !x4::gate::active()
        || !x4::gate::on_frame_thread()
        || request.is_null()
    {
        cuts.cut_plain.fetch_add(1, Ordering::SeqCst);
        return x4_cut(first, priority);
    }
    cuts.cut_calls.fetch_add(1, Ordering::SeqCst);
    let test_begin = cuts.cut_begin.get();
    let mut at =
        if test_begin.is_null() { image::load_global(&speak::global::SET_FIRST) } else { test_begin };
    let test_end = cuts.cut_end.get();
    let end = if test_end.is_null() { image::address(speak::global::SET.rva) } else { test_end };
    let owner_wanted = STATE.lines.request_owner.get();
    let none = c_api::key_none();
    let mut best = Address::new(0);
    let mut best_class = 0u32;
    let mut best_key = 0u64;
    let (mut all, mut same) = (0u32, 0u32);
    let mut steps = 0;
    while !at.is_null() && at != end && steps < WALK_STEPS {
        let data: Address = at.offset(node::proposed::VALUE).load_plain();
        if accepts(data, request) {
            all += 1;
            let owner = speaker_owner(data);
            if (if owner != 0 { owner } else { 1 }) == owner_wanted {
                same += 1;
                let runtime: u64 = data.offset(speak::ENTITY_ID).load_plain();
                let mut class = none;
                let mut key = if runtime != 0 { c_api::world_identity_key(runtime, &mut class) } else { 0 };
                if key == 0 {
                    key = runtime;
                    class = none;
                }
                if best.is_null() || class < best_class || (class == best_class && key < best_key) {
                    best = data;
                    best_class = class;
                    best_key = key;
                }
            }
        }
        steps += 1;
        at = set_next(at);
    }
    cut_row(request, Address::new(first.value()), best, all, same);
    if best.is_null() {
        cuts.cut_none.fetch_add(1, Ordering::SeqCst);
        return 1; // nothing of this player's: another player's line goes on
    }
    cuts.cut_ended.fetch_add(1, Ordering::SeqCst);
    x4_cut(Opaque::of_value(best.value()), priority)
}

/// The first walk's question for a line in progress: 1 X4's compare decides (the requesting player's line, or no
/// request of ours), 0 another player's line goes on (C: spl_first_same).
pub fn first_same(data: Address) -> u8 {
    let cuts = &STATE.cuts;
    let request = STATE.lines.request_data.get();
    if STATE.answer.armed.get() == 0
        || !x4::gate::active()
        || !x4::gate::on_frame_thread()
        || request.value() == 0
    {
        cuts.first_plain.fetch_add(1, Ordering::SeqCst);
        return 1;
    }
    let owner = speaker_owner(data);
    if (if owner != 0 { owner } else { 1 }) == STATE.lines.request_owner.get() {
        cuts.first_same.fetch_add(1, Ordering::SeqCst);
        return 1;
    }
    cuts.first_other.fetch_add(1, Ordering::SeqCst);
    0
}
