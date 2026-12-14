//! The apply of a mission event on every PC: the cue resolved, the export called in the slot's scope, and what
//! ran written for the replay's record.
use x4::{CText, Row};

use super::c_api::{self, FAMILY_MISSIONS};
use super::events_verify::verify_mission_length;
use super::references_resolve::{Resolved, resolve_reference};
use super::state::{STATE, bump};
use super::types::{ACTIVE, BRIEFING_START, BRIEFING_STOP, REF, TEXTURE_BYTES};

/// `what` holds exactly this text (C's `snprintf(what, capacity, "...")` of a literal).
fn write_what(what: &mut [u8], text: &str) {
    Row::begin(what).append_text(text);
}

/// One mission event, on every PC in the probe's frame: 1 and X4's answer in `what`; 0 and why nothing ran
/// (gone: the same everywhere); -1 stops (a reference that differs, a bad decode) (uimis_run).
pub fn apply_mission(slot: u32, data: &[u8], what: &mut [u8]) -> i32 {
    let mut id = 0u64;
    let mut resolved = Resolved::Same;
    write_what(what, "refused");
    if (slot != 1 && c_api::missions_per_player() == 0)
        || c_api::families() & FAMILY_MISSIONS == 0
        || verify_mission_length(data) as usize != data.len()
    {
        write_what(what, "decode");
        return -1;
    }
    let k = data[0];
    let mut reference = [0u8; REF];
    reference.copy_from_slice(&data[1..1 + REF]);
    let none = k == ACTIVE && reference == [0u8; REF];
    if !none {
        resolved = resolve_reference(&reference, &mut id);
    }
    if resolved == Resolved::Mismatch {
        write_what(what, "ref_mismatch");
        return -1;
    }
    let name = c_api::export_name(k);
    if resolved == Resolved::Gone {
        bump(&STATE.counts.gone);
        c_api::stale_bump();
        Row::begin(what).append_ctext(name).append_text(":gone");
        return 0;
    }
    let Some(function) = STATE.functions.at(usize::from(k)) else {
        write_what(what, "no_function");
        return -1;
    };
    let (mut a1, mut a2) = (0u64, 0u64);
    if k == BRIEFING_START {
        let at = 1 + REF;
        let length = usize::from(data[at + 1]);
        a2 = u64::from(data[at]);
        let name = briefing_texture(slot, c_api::local_slot(), &data[at + 2..at + 2 + length]);
        STATE.texture.with_mut(|texture| {
            texture[..name.len()].copy_from_slice(name);
            texture[name.len()] = 0;
        });
        a1 = c_api::texture_address();
    } else if k == BRIEFING_STOP {
        a1 = u64::from(data[1 + REF]);
    }
    // Slot k's call in slot k's scope: MD's player is slot k's in what it reaches.
    if slot != 1 && c_api::call_enter(slot) == 0 {
        write_what(what, "mpp_scope");
        return -1;
    }
    let result = function(id, a1, a2);
    if slot != 1 && c_api::call_leave(slot) == 0 {
        write_what(what, "mpp_leave");
        return -1;
    }
    bump(&STATE.counts.applied);
    write_done(what, k, name, id, a1, a2, result);
    1
}

/// What ran: "Name(id)=answer", "Name(id,texture,flag)", "Name(id,flag)" or "Name(id)".
fn write_done(what: &mut [u8], k: u8, name: CText, id: u64, a1: u64, a2: u64, result: u64) {
    let mut row = Row::begin(what);
    row.append_ctext(name).append_text("(").append_u64(id);
    if k == ACTIVE {
        row.append_text(")=").append_uint((result & 0xff) as u32);
    } else if k == BRIEFING_START {
        let texture: [u8; TEXTURE_BYTES] = STATE.texture.load();
        row.append_text(",").append_chars(&texture).append_text(",").append_uint(a2 as u32).append_text(")");
    } else if k == BRIEFING_STOP {
        row.append_text(",").append_uint(a1 as u32).append_text(")");
    } else {
        row.append_text(")");
    }
}

/// Every client starts the same briefing. Only the opener uses the menu's render target.
fn briefing_texture(slot: u32, local: u32, name: &[u8]) -> &[u8] {
    if slot == local { name } else { br"x4lan\briefing\hidden" }
}

#[cfg(test)]
mod texture_tests {
    use super::{TEXTURE_BYTES, briefing_texture};

    /// Checks that only the client that opened the briefing gets its texture.
    #[test]
    fn briefing_only_draws_on_the_opening_client() {
        let full = [b't'; TEXTURE_BYTES - 1];
        for slot in [1, 2, 3, 8] {
            for local in [1, 2, 3, 8] {
                let name = briefing_texture(slot, local, &full);
                if slot == local {
                    assert_eq!(name, &full);
                } else {
                    assert_eq!(name, br"x4lan\briefing\hidden");
                }
            }
        }
    }
}
