//! Validation of an event of op 0x48 or 0x49: the slot, the family and the exact length, at capture and apply.
use core::ffi::CStr;

use super::c_api::{self, FAMILY_CONVERSATION, FAMILY_MISSIONS, OP_CONVERSATION, OP_MISSION};
use super::types::{
    BRIEFING_START, BRIEFING_STOP, C_ANSWER, C_HIRE_MONEY, C_OFFER, C_SKIPLINE, CONV_GLOBALS, KINDS, REF,
    TEXTURE_MAX,
};

/// A mission event's length from its kind and arguments, 0 when it cannot be one (uimis_mission_length).
pub fn verify_mission_length(data: &[u8]) -> u32 {
    if data.is_empty() || data[0] == 0 || usize::from(data[0]) >= KINDS {
        return 0;
    }
    let n = data.len();
    let mut at = 1 + REF;
    if data[0] == BRIEFING_START {
        if n < at + 2 || data[at] > 1 || usize::from(data[at + 1]) > TEXTURE_MAX {
            return 0;
        }
        at += 2 + usize::from(data[at + 1]);
    } else if data[0] == BRIEFING_STOP {
        if n < at + 1 || data[at] > 1 {
            return 0;
        }
        at += 1;
    }
    at as u32
}

/// A mission offer's interaction: its wire number and the offer cue's reference, nothing more (uimis_offer_shape).
pub fn offer_shape(data: &[u8]) -> bool {
    data.len() == 1 + REF && data[0] == C_OFFER
}

/// Ok when `slot` may send this event of op 0x48 or 0x49 as it is; else the reason (uimis_event_ok).
/// Slots 2+ send conversation events, an offer's interaction among them, only with conversation owners.
pub fn verify_event(slot: u32, op: u32, data: &[u8]) -> Result<(), &'static CStr> {
    let families = c_api::families();
    let n = data.len();
    if op == OP_MISSION {
        if families & FAMILY_MISSIONS == 0
            || (slot != 1 && c_api::missions_per_player() == 0)
            || verify_mission_length(data) as usize != n
        {
            return Err(c"ui_missions");
        }
        return Ok(());
    }
    if op == OP_CONVERSATION {
        let refused = families & FAMILY_CONVERSATION == 0
            || (slot != 1 && c_api::conversation_owners() == 0)
            || n < 2
            || data[0] == 0
            || (u32::from(data[0]) > CONV_GLOBALS
                && !matches!(data[0], C_HIRE_MONEY | C_ANSWER | C_SKIPLINE | C_OFFER))
            || (data[0] == C_SKIPLINE && data != [C_SKIPLINE, 0])
            || (data[0] == C_OFFER && !offer_shape(data))
            || (data[0] == C_ANSWER
                && ((slot != 1 && c_api::conversation_owners() == 0)
                    || n != 11
                    || data[1] != 1
                    || data[2] != 3));
        if refused {
            return Err(c"ui_conversation");
        }
        return Ok(());
    }
    Err(c"ui_op")
}
