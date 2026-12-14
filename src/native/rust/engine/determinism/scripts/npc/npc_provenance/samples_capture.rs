//! One row per traced cue execution (npc_trigger asks for it): the cue, its event, state, links, ancestors,
//! owner and event values, when the current frame brackets this cue's run; the event, the links and X4's
//! current ExecState read again at the end (C's npc_provenance_capture).
use x4::Address;
use x4::data::{cue, event, script_event_handler};

use super::c_api;
use super::cues_read::{cue_read, decode};
use super::frames_scope::{current_matches, frame_at, native_current};
use super::guards_read::failure;
use super::owners_read::owner;
use super::state::STATE;
use super::types::{
    FLAG_ANCESTRY, FLAG_CUE, FLAG_LINK, FLAG_MOVED, FLAG_UNFRAMED, Frame, LIMIT, LINKS, OWNER_AI,
    OWNER_NATIVE, OWNER_OTHER, PARENTS, Sample, VALUE_UNMAPPED, VALUE_UNRESOLVED, VALUE_UNRESOLVED_CUE,
    text_set,
};

/// Bytes of the cue's current event record.
const EVENT_BYTES: usize = event::MD_EVENT_RECORD_SIZE as usize;
/// The cue's links read from its parent pointer on: parent, (unused), template, root, namespace.
const LINK_WORDS: usize = 5;
/// The words of the links a row keeps, in its order: parent, template, root, namespace.
const LINK_INDICES: [usize; LINKS] = [0, 2, 3, 4];

/// The row of the cue execution `exec` at `tick` under NPC trigger row `trigger`.
pub fn capture(exec: usize, tick: u64, trigger: u64) {
    if STATE.enabled.get() == 0 {
        return;
    }
    STATE.calls.bump();
    let index = STATE.count.get() as usize;
    if index == LIMIT {
        STATE.overflows.bump();
        failure();
        return;
    }
    STATE.count.set(index as u32 + 1);
    let mut s = Sample::ZERO;
    s.tick = tick;
    s.trigger = trigger;
    text_set(&mut s.cue.name, b"unreadable");
    text_set(&mut s.owner.name, b"none");
    for link in &mut s.links {
        text_set(&mut link.name, b"none");
    }
    let frame = frame_at(c_api::provenance_current());
    match frame.filter(|frame| frames_cue(frame, exec)) {
        Some(frame) => cue_capture(&mut s, frame, exec),
        None => s.flags |= FLAG_UNFRAMED,
    }
    for value in &s.values {
        if matches!(value.kind, VALUE_UNRESOLVED | VALUE_UNMAPPED | VALUE_UNRESOLVED_CUE) {
            STATE.unresolved.bump();
        }
    }
    if s.owner_status == OWNER_NATIVE
        || s.owner_kind == OWNER_OTHER
        || (s.owner_kind == OWNER_AI && s.owner_saved == 0)
    {
        STATE.unowned.bump();
    }
    if s.flags != 0 {
        failure();
    }
    STATE.samples.set_at(index, s);
}

/// The frame brackets the run of the cue `exec` (and no frame is over the depth).
fn frames_cue(frame: &Frame, exec: usize) -> bool {
    c_api::overflow_depth() == 0
        && frame.readable.get() != 0
        && frame.own.get().exec == exec
        && frame.own.get().tag == cue::CONTEXT_REF_TYPE
}

/// The cue's part of the row.
fn cue_capture(s: &mut Sample, frame: &Frame, exec: usize) {
    s.depth = frame.depth.get();
    let cue_at = frame.own.get().context;
    let mut event_record = [0u8; EVENT_BYTES];
    let mut links = [0usize; LINK_WORDS];
    if !record_read(s, cue_at, &mut event_record, &mut links) {
        s.flags |= FLAG_CUE;
        return;
    }
    s.event = record_u32(&event_record, 0);
    for (link, word) in s.links.iter_mut().zip(LINK_INDICES) {
        if !cue_read(links[word], link) {
            s.flags |= FLAG_LINK;
        }
    }
    ancestry_read(s, cue_at, links[0]);
    owner(s, frame);
    let event_type = s.event;
    for (slot, value) in s.values.iter_mut().enumerate() {
        // Each value is 16 bytes from +8: its type tag, then its payload at +8.
        let tag = record_u32(&event_record, 8 + slot * 16);
        let payload = record_u64(&event_record, 16 + slot * 16);
        *value = decode(event_type, slot as u32, tag, payload);
    }
    let mut after = [0u8; EVENT_BYTES];
    let mut links_after = [0usize; LINK_WORDS];
    let cue_record = Address::new(cue_at);
    let same = cue_record.offset(script_event_handler::EVENT_ID).read_into(&mut after)
        && after == event_record
        && cue_record.offset(cue::PARENT).read_slice(&mut links_after)
        && links_after == links
        && native_current() == Some(frame.native_parent.get())
        && current_matches(exec);
    if !same {
        s.flags |= FLAG_MOVED;
    }
}

/// The cue's name and token, current event record, links, state, target state, activation time and block,
/// read in that order into the row as far as they read; false at the first that does not.
fn record_read(s: &mut Sample, cue_at: usize, event_record: &mut [u8], links: &mut [usize]) -> bool {
    let record = Address::new(cue_at);
    if !cue_read(cue_at, &mut s.cue)
        || !record.offset(script_event_handler::EVENT_ID).read_into(event_record)
        || !record.offset(cue::PARENT).read_slice(links)
    {
        return false;
    }
    let Some(state) = record.offset(cue::STATE).read::<u32>() else { return false };
    s.state = state;
    let Some(pending) = record.offset(cue::TARGET_STATE).read::<u32>() else { return false };
    s.pending = pending;
    let Some(time) = record.offset(cue::ACTIVATION).read::<u64>() else { return false };
    s.time = time;
    let Some(block) = record.offset(cue::BLOCK).read::<u32>() else { return false };
    s.block = block;
    true
}

/// The cue's ancestors from `parent` on, at most PARENTS: a cycle (to the cue or an ancestor) or more
/// ancestors than PARENTS flag the ancestry, an unreadable one the links.
fn ancestry_read(s: &mut Sample, cue_at: usize, first: usize) {
    let mut parents = [0usize; PARENTS];
    let mut parent = first;
    while parent != 0 && (s.ancestry_count as usize) < PARENTS {
        let index = s.ancestry_count as usize;
        if parent == cue_at || parents[..index].contains(&parent) {
            s.flags |= FLAG_ANCESTRY;
            break;
        }
        parents[index] = parent;
        if !cue_read(parent, &mut s.ancestry[index]) {
            s.flags |= FLAG_LINK;
            break;
        }
        match Address::new(parent).offset(cue::PARENT).read::<usize>() {
            Some(next) => parent = next,
            None => {
                s.flags |= FLAG_LINK;
                break;
            }
        }
        s.ancestry_count += 1;
    }
    if parent != 0 && s.ancestry_count as usize == PARENTS {
        s.flags |= FLAG_ANCESTRY;
    }
}

/// The u32 at `at` of an event record.
fn record_u32(record: &[u8], at: usize) -> u32 {
    u32::from_le_bytes([record[at], record[at + 1], record[at + 2], record[at + 3]])
}

/// The u64 at `at` of an event record.
fn record_u64(record: &[u8], at: usize) -> u64 {
    u64::from(record_u32(record, at)) | (u64::from(record_u32(record, at + 4)) << 32)
}
