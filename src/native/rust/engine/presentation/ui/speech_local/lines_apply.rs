//! A line's start: SpeakNextLine's four calls come here, and an owned speaker's line starts with its owner's
//! answer (muted where the owner is another player or a join catches up).
use core::sync::atomic::Ordering;

use x4::Address;
use x4::c::Opaque;
use x4::data::entity_speak_data as speak;

use super::answer_set::{set, site};
use super::c_api;
use super::rows_write::{data_state, entry, row};
use super::speakers_find::speaker_owner;
use super::state::STATE;
use super::subtitles_filter::started_note;
use super::types::ROW_START;

/// A start's row after X4's SpeakNextLine: the speak data's state, the line's start (the unpaused clock) and its
/// duration as bits, its offset, variant and voice handle (C: spl_start_answer).
fn start_answer(at: u32, data: Address) {
    let (mut start, mut duration, mut offset) = (0u64, 0u64, 0u64);
    let (mut variant, mut handle) = (0u32, 0u32);
    if !data.is_null() {
        start = data.offset(speak::LINE_START).read::<u64>().unwrap_or(0);
        duration = data.offset(speak::DURATION).read::<u64>().unwrap_or(0);
        offset = data.offset(speak::OFFSET).read::<u64>().unwrap_or(0);
        variant = data.offset(speak::proposed::VARIANT).read::<u32>().unwrap_or(0);
        handle = data.offset(speak::VOICE_HANDLE).read::<u32>().unwrap_or(0);
    }
    let row = entry(at);
    row.all.set(handle);
    let mut state = row.state.get();
    state[1] = data_state(data);
    row.state.set(state);
    row.start.set(start);
    row.duration.set(duration);
    row.offset.set(offset);
    row.variant.set(variant);
}

/// SpeakNextLine for `data` with the answer of its owner, or of the frame it starts in (C: spl_next).
pub fn next(data: Opaque) {
    let x4_next = STATE.lines.next_original.get().unwrap_or_else(c_api::next_function);
    let answer = &STATE.answer;
    let at_data = Address::new(data.value());
    let here = answer.armed.get() != 0 && x4::gate::active() && x4::gate::on_frame_thread();
    let owner = if here { speaker_owner(at_data) } else { 0 };
    if owner == 0 {
        if !here {
            x4_next(data);
            return;
        }
        if answer.lazy.get() != 0 {
            site(answer.muted.get()); // the answer of the frame this line starts in
        }
        let at = row(ROW_START, at_data, Address::new(0), 0, answer.muted.get());
        started_note(at_data, answer.muted.get() != 0);
        x4_next(data);
        start_answer(at, at_data);
        return;
    }
    let before = answer.muted.get();
    let mute = c_api::catching_up() || c_api::own_slot() != owner;
    let at = row(ROW_START, at_data, Address::new(0), owner, i32::from(mute));
    started_note(at_data, mute);
    let counter = if mute { &STATE.lines.lines_muted } else { &STATE.lines.lines_played };
    counter.fetch_add(1, Ordering::SeqCst);
    set(i32::from(mute));
    if answer.lazy.get() != 0 {
        site(answer.muted.get());
    }
    x4_next(data);
    start_answer(at, at_data);
    if answer.armed.get() != 0 {
        set(before);
        if answer.lazy.get() != 0 && answer.owner_depth.get() == 0 {
            site(answer.muted.get());
        }
    }
}
