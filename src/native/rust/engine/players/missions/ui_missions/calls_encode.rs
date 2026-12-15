//! The capture: the UI guard's hook asks for every call it would refuse; a mission export or a conversation
//! global of the families becomes a replay event of op 0x48 or 0x49, and X4's function does not run here.
use x4::c::Word;
use x4::{Address, CText, float, math};

use super::c_api::{self, EVENT_MAX, FAMILY_CONVERSATION, FAMILY_MISSIONS, OP_CONVERSATION, OP_MISSION};
use super::kinds_find::{find_conversation_kind, find_mission_kind};
use super::references_encode::encode_reference;
use super::rows_write::write_row;
use super::state::{STATE, bump};
use super::types::{
    ACTIVE, BRIEFING_START, BRIEFING_STOP, C_ANSWER, C_SELECT, CODEC_NUMBER, CODEC_ONE, REF, TEXTURE_MAX,
};

/// Dialog keys have no arguments. Skip-line has no corresponding conversation global to count.
pub fn send_dialog(kind: u32) -> bool {
    if !STATE.armed.is_set() || c_api::families() & FAMILY_CONVERSATION == 0 {
        return false;
    }
    if c_api::push(OP_CONVERSATION, &[kind as u8, 0]) == 0 {
        return false;
    }
    if (kind as usize) < super::types::CONV_KINDS {
        bump(&STATE.counts.conv_captured[kind as usize]);
    }
    write_row(OP_CONVERSATION, kind, 0);
    true
}

/// Slots 2+ only with missions per player, or as the conversation's owner: false when this call is not ours
/// to take for the capturing slot.
fn slot_may(lua: bool, answer: bool) -> bool {
    if answer {
        return !(c_api::conversation_owners() == 0 && c_api::capture_slot() != 1);
    }
    if lua {
        return if c_api::conversation_owners() != 0 {
            c_api::owner_may(c_api::capture_slot()) != 0
        } else {
            c_api::capture_slot() == 1
        };
    }
    !(c_api::capture_slot() != 1 && c_api::missions_per_player() == 0)
}

/// 1 = captured (X4's function does not run here, `ret` is its answer), 0 = not ours: the guard refuses as
/// before (uimis_guard).
pub fn encode_call(name: CText, lua: bool, frame: Address, ret: Word<u64>) -> bool {
    ret.set(0);
    let families = c_api::families();
    if c_api::replay_armed() == 0
        || !STATE.armed.is_set()
        || families & (FAMILY_MISSIONS | FAMILY_CONVERSATION) == 0
    {
        return false;
    }
    let answer =
        lua && families & FAMILY_CONVERSATION != 0 && find_conversation_kind(name) == u32::from(C_ANSWER);
    if !slot_may(lua, answer) {
        return false;
    }
    if lua { encode_conversation(name, frame) } else { encode_mission(name, frame, ret) }
}

/// The guard's dispatch (uiguard_claim_by) for a claimed entry: its name and kind into encode_call (uimis_claim).
pub fn encode_claimed(index: u32, frame: Address, ret: Word<u64>) -> bool {
    encode_call(c_api::entry_name(index), c_api::entry_is_lua(index) != 0, frame, ret)
}

/// A Lua call's first number argument through the reader set at arming; `absent` when there is no Lua state or
/// no reader.
fn lua_number(frame: Address, absent: f64) -> f64 {
    c_api::read_lua_number(c_api::guard_arg(frame, 0)).unwrap_or(absent)
}

/// A conversation global or the answer, as an event of op 0x49.
fn encode_conversation(name: CText, frame: Address) -> bool {
    let families = c_api::families();
    let k = if families & FAMILY_CONVERSATION != 0 { find_conversation_kind(name) } else { 0 };
    if k == 0 {
        return false;
    }
    let mut data = [0u8; EVENT_MAX];
    let mut n = 0usize;
    data[n] = k as u8;
    n += 1;
    // The answer carries the notification's sequence: an interaction ID is this client's own.
    if k == u32::from(C_ANSWER) {
        // Without conversation owners the conversation that follows is MD's player's: slot 1 only.
        if c_api::capture_slot() != 1 && c_api::conversation_owners() == 0 {
            c_api::note_refusal(name, CText::of(c"slot"));
            return false;
        }
        let id = lua_number(frame, 0.0);
        let seq = if (1.0..=2_147_483_647.0).contains(&id) && math::floor(id) == id {
            f64::from(c_api::interaction_seq(float::to_i32_c(id)))
        } else {
            0.0
        };
        if seq.is_nan() || seq < 1.0 {
            bump(&STATE.counts.unmapped);
            c_api::note_refusal(name, CText::of(c"not_a_question"));
            return false;
        }
        n = put_number(&mut data, n, seq);
        if c_api::push(OP_CONVERSATION, &data[..n]) == 0 {
            return false;
        }
        bump(&STATE.counts.answers);
        write_row(OP_CONVERSATION, k, float::to_u64_c(seq));
        return true;
    }
    // The button, in the core codec's form: count 1, the number tag, the double's bytes.
    if k == u32::from(C_SELECT) {
        let button = lua_number(frame, -1.0);
        if !(0.0..=255.0).contains(&button) || math::floor(button) != button {
            bump(&STATE.counts.unmapped);
            c_api::note_refusal(name, CText::of(c"argument"));
            return false;
        }
        n = put_number(&mut data, n, button);
    } else {
        data[n] = 0;
        n += 1;
    }
    if c_api::push(OP_CONVERSATION, &data[..n]) == 0 {
        return false;
    }
    bump(&STATE.counts.conv_captured[k as usize]);
    write_row(OP_CONVERSATION, k, 0);
    true
}

/// One number in the codec's form at `n` (count 1, the number tag, the double's 8 bytes): the new length.
fn put_number(data: &mut [u8; EVENT_MAX], n: usize, value: f64) -> usize {
    data[n] = CODEC_ONE;
    data[n + 1] = CODEC_NUMBER;
    data[n + 2..n + 10].copy_from_slice(&value.to_ne_bytes());
    n + 10
}

/// A mission export, as an event of op 0x48: which export, the cue as a reference, the briefing's arguments.
fn encode_mission(name: CText, frame: Address, ret: Word<u64>) -> bool {
    let k = if c_api::families() & FAMILY_MISSIONS != 0 { find_mission_kind(name) } else { 0 };
    if k == 0 {
        return false;
    }
    let id = c_api::guard_arg(frame, 0);
    let mut data = [0u8; EVENT_MAX];
    let mut n = 0usize;
    data[n] = k as u8;
    n += 1;
    // SetActiveMission(0), no active mission, travels as a reference of zeros.
    if k == u32::from(ACTIVE) && id == 0 {
        data[n..n + REF].fill(0);
        n += REF;
    } else {
        let mut reference = [0u8; REF];
        if !encode_reference(&mut reference, id) {
            bump(&STATE.counts.unmapped);
            c_api::note_refusal(name, CText::of(c"unmapped"));
            return false;
        }
        data[n..n + REF].copy_from_slice(&reference);
        n += REF;
    }
    if k == u32::from(BRIEFING_START) {
        let texture = c_api::texture_text(c_api::guard_arg(frame, 1));
        let Some(texture) = texture.filter(|texture| texture.len() <= TEXTURE_MAX) else {
            c_api::note_refusal(name, CText::of(c"texture"));
            return false;
        };
        data[n] = u8::from(c_api::guard_arg(frame, 2) & 0xff != 0);
        data[n + 1] = texture.len() as u8;
        n += 2;
        data[n..n + texture.len()].copy_from_slice(texture);
        n += texture.len();
    } else if k == u32::from(BRIEFING_STOP) {
        data[n] = u8::from(c_api::guard_arg(frame, 1) & 0xff != 0);
        n += 1;
    }
    if c_api::push(OP_MISSION, &data[..n]) == 0 {
        return false;
    }
    bump(&STATE.counts.captured[k as usize]);
    write_row(OP_MISSION, k, id);
    if k == u32::from(ACTIVE) {
        ret.set(1); // the menus do not read it; the call took
    }
    true
}
