//! Cues as rows name them: a cue's path (through an ExecState made for it) and its local token, given the
//! first time its pointer and ID are seen together; an ID already observed and still live becomes its token
//! again (C's npc_provenance_cue_read, _cue_token). And the event values a row decodes (C's
//! npc_provenance_decode).
use x4::Address;
use x4::data::{cue, event, exec_state, value};

use super::c_api;
use super::state::STATE;
use super::types::{
    CUES, CueToken, Link, VALUE_CUE, VALUE_NO_SOURCE, VALUE_SAVED, VALUE_UNMAPPED, VALUE_UNRESOLVED,
    VALUE_UNRESOLVED_CUE, Value, text_set,
};

/// Bytes of the ExecState made for naming a cue (C's `unsigned char exec[0x50]`).
const EXEC_BYTES: usize = 0x50;

/// The cue's ID (read at its +8).
fn cue_id(cue_at: usize) -> Option<u64> {
    Address::new(cue_at).offset(cue::ID).read::<u64>()
}

/// The cue at `cue_at` into `link`: its name ("none", "unreadable" or its path) and its token; false when
/// it is unreadable or its ID moved, its ID is another live pointer's or the token table is full.
pub fn cue_read(cue_at: usize, link: &mut Link) -> bool {
    *link = Link::ZERO;
    text_set(&mut link.name, b"none");
    if cue_at == 0 {
        return true;
    }
    // An ExecState whose context is the cue: the cue name reader takes nothing else.
    let mut exec = [0u8; EXEC_BYTES];
    exec[exec_state::CONTEXT_TYPE..exec_state::CONTEXT_TYPE + 4]
        .copy_from_slice(&cue::CONTEXT_REF_TYPE.to_le_bytes());
    exec[exec_state::CONTEXT_DATA..exec_state::CONTEXT_DATA + 8]
        .copy_from_slice(&cue_at.wrapping_add(cue::SCRIPT_REF_BASE).to_le_bytes());
    let id = cue_id(cue_at).filter(|&id| id != 0);
    let named = id.is_some()
        && c_api::cue_name_ex(Address::new(exec.as_mut_ptr() as usize), &mut link.name) == 1
        && cue_id(cue_at) == id;
    let Some(id) = id.filter(|_| named) else {
        text_set(&mut link.name, b"unreadable");
        return false;
    };
    let count = STATE.cue_count.get() as usize;
    for i in 0..count {
        let entry = STATE.cues.at(i);
        if entry.pointer == cue_at && entry.id == id {
            link.token = entry.token;
            return true;
        }
        // IDs must be unique while their observed pointer remains live.
        if entry.id == id && entry.pointer != cue_at {
            return false;
        }
    }
    if count == CUES {
        STATE.overflows.bump();
        return false;
    }
    let token = count as u64 + 1;
    STATE.cues.set_at(count, CueToken { pointer: cue_at, id, token });
    STATE.cue_count.set(count as u32 + 1);
    link.token = token;
    true
}

/// The token of the cue with ID `id`: only an already observed cue whose pointer still holds that ID (a LOCAL
/// correlation token); 0 otherwise.
pub fn cue_token(id: u64) -> u64 {
    if id == 0 {
        return 0;
    }
    for i in 0..STATE.cue_count.get() as usize {
        let entry = STATE.cues.at(i);
        if entry.id == id {
            return if cue_id(entry.pointer) == Some(id) { entry.token } else { 0 };
        }
    }
    0
}

/// Event value `slot` of an `event` with type tag `tag` and `payload`: decoded only for known event and
/// value types (slot 0 of an object or cue signal), others stay opaque (VALUE_UNRESOLVED).
pub fn decode(event_type: u32, slot: u32, tag: u32, payload: u64) -> Value {
    let mut decoded = Value { tag, kind: VALUE_UNRESOLVED, value: 0 };
    let signalled = event_type == event::MD_OBJECT_SIGNALLED || event_type == event::MD_CUE_SIGNALLED;
    if slot == 0 && event_type == event::MD_OBJECT_SIGNALLED && tag == value::TYPE_COMPONENT {
        decoded.value = c_api::world_identity_lookup(payload);
        decoded.kind = if decoded.value != 0 { VALUE_SAVED } else { VALUE_UNMAPPED };
    } else if slot == 0 && signalled && tag == 0 {
        decoded.kind = VALUE_NO_SOURCE;
    } else if slot == 0 && event_type == event::MD_CUE_SIGNALLED && tag == value::SCRIPT_VALUE_TYPE_CUE {
        decoded.value = cue_token(payload);
        decoded.kind = if decoded.value != 0 { VALUE_CUE } else { VALUE_UNRESOLVED_CUE };
    }
    decoded
}
