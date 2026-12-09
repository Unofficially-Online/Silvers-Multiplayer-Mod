//! The saver's packing of the seats' flags, the players' own words and the controllers' words that a load does not
//! restore (pilot_state's seat_flags, pk_fields and pctl blobs).
use x4::Address;
use x4::data;

use super::c_api;
use super::state::STATE;
use super::types::{PCTL_WORDS, PK_WORDS, SEAT_FLAG_BYTES, SLOTS};

/// P_k's own fields the resume's rebuild (vps_make) starts at their defaults: a word with a flag inside, and two
/// times (-1.0 on a new player); C's pjoin_pk_offsets.
pub const PK_OFFSETS: [usize; PK_WORDS] =
    [data::player::WORD_6A08, data::player::TIME_6E48, data::player::TIME_6E50];

/// Slot k's seat flags from pilot_slots: authority, assist[2], agent_mode, no_highway, throttle, length
/// (pjoin_seat_pack).
pub fn seat_pack(k: u32) {
    let flags = &mut STATE.seat_flags.bytes_mut()[k as usize * SEAT_FLAG_BYTES..][..SEAT_FLAG_BYTES];
    flags.fill(0);
    flags[0] = c_api::slot_authority(k);
    flags[1] = c_api::slot_assist(k, 0);
    flags[2] = c_api::slot_assist(k, 1);
    flags[3] = c_api::slot_agent_mode(k);
    flags[4] = c_api::slot_no_highway(k);
    flags[5..9].copy_from_slice(&c_api::slot_throttle_bits(k).to_le_bytes());
    flags[9..13].copy_from_slice(&c_api::slot_length(k).to_le_bytes());
}

/// Each slot's three P_k words, read from the live player; 0 for a word that cannot be read (pjoin_pk_pack).
pub fn pk_pack() {
    let fields = STATE.pk_fields.bytes_mut();
    fields.fill(0);
    for k in 2..=SLOTS as u32 {
        let mut i = 0;
        while !c_api::slot_player(k).is_null() && i < PK_WORDS {
            let at = (k as usize * PK_WORDS + i) * 8;
            if !c_api::slot_player(k).offset(PK_OFFSETS[i]).read_into(&mut fields[at..at + 8]) {
                fields[at..at + 8].fill(0);
            }
            i += 1;
        }
    }
}

/// Slot k's PlayerController: slot 1 X4's own (pilot_native's), slot k pilot_slots' (pjoin_pctl_of).
pub fn pctl_of(k: u32) -> Address {
    if k == 1 {
        c_api::native_controller()
    } else if k as usize <= SLOTS {
        c_api::slot_controller(k)
    } else {
        Address::NULL
    }
}

/// Each slot controller's words of the offsets table, [k][0] = 1 when carried; a slot whose controller is absent
/// or unreadable carries nothing (pjoin_pctl_pack).
pub fn pctl_pack() {
    let words = STATE.pctl.bytes_mut();
    words.fill(0);
    for k in 1..=SLOTS as u32 {
        let row = k as usize * (PCTL_WORDS + 1);
        let controller = pctl_of(k);
        let mut ok = !controller.is_null();
        let mut i = 0;
        while ok && i < PCTL_WORDS {
            let at = (row + i + 1) * 8;
            let offset = usize::from(c_api::pctl_offset(i as u32));
            ok = controller.offset(offset).read_into(&mut words[at..at + 8]);
            i += 1;
        }
        if ok {
            super::word_set(words, row, 1);
        } else {
            words[row * 8..(row + PCTL_WORDS + 1) * 8].fill(0);
        }
    }
}
