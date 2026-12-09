//! The joiner's writing back of the seats' flags, the players' own words and the controllers' words (unguarded
//! stores into X4's objects, as C's memcpy), with the controller snapshots around them.
use super::state::STATE;
use super::types::{PCTL_WORDS, PK_WORDS, SEAT_FLAG_BYTES, SLOTS};
use super::words_read::{PK_OFFSETS, pctl_of};
use super::{c_api, word_get};

/// Slot k's three P_k words written into the rebuilt player (pjoin_pk_unpack).
pub fn pk_unpack(k: u32) {
    let mut i = 0;
    while !c_api::slot_player(k).is_null() && i < PK_WORDS {
        let value = word_get(STATE.pk_fields.bytes_mut(), k as usize * PK_WORDS + i);
        c_api::slot_player(k).offset(PK_OFFSETS[i]).store_plain::<u64>(value);
        i += 1;
    }
}

/// The three double quaternions among the controller words (pjoin_pctl_quat).
pub fn pctl_quat(at: u16) -> bool {
    (0x428..0x448).contains(&at) || (0x530..0x550).contains(&at) || (0x5d0..0x5f0).contains(&at)
}

/// The slot-1-only word group of `at` native_gate_join_slotk_words may let through for slot k (1 the quaternions,
/// 2 the step's dt, 4 +0x3f8..+0x420, 8 +0x4d8/+0x4e0, 16 the factors, 32 the transform copy; 0 none).
pub fn pctl_group(at: u16) -> u32 {
    if pctl_quat(at) {
        return 1;
    }
    if at == 0x3c0 {
        return 2;
    }
    if (0x3f8..=0x420).contains(&at) {
        return 4;
    }
    if at == 0x4d8 || at == 0x4e0 {
        return 8;
    }
    if (0x6f8..=0x710).contains(&at) {
        return 16;
    }
    if (0x320..=0x358).contains(&at) {
        return 32;
    }
    0
}

/// Words that go to slot 1 only: a rebuilt slot k's controller builds its containers in its first update, and with
/// these its transforms came out far from the session's (pjoin_pctl_slot1_only).
pub fn pctl_slot1_only(at: u16) -> bool {
    if c_api::slotk_quats() != 0 && pctl_quat(at) {
        return false;
    }
    if c_api::slotk_mask() & pctl_group(at) != 0 {
        return false;
    }
    (0x320..=0x358).contains(&at)
        || at == 0x3c0
        || (0x3f8..=0x430).contains(&at)
        || at == 0x440
        || at == 0x4d8
        || at == 0x4e0
        || at == 0x530
        || at == 0x538
        || at == 0x548
        || at == 0x5d0
        || at == 0x5d8
        || at == 0x5e8
        || (0x6f8..=0x710).contains(&at)
}

/// Slot k's carried controller words written into its controller (slot 1: X4's own), the first SNAP bytes read
/// just before and just after (pjoin_pctl_unpack).
pub fn pctl_unpack(k: u32) {
    let controller = pctl_of(k);
    let row = k as usize * (PCTL_WORDS + 1);
    if controller.is_null() || word_get(STATE.pctl.bytes_mut(), row) == 0 {
        return;
    }
    if k as usize <= SLOTS {
        let ok = controller.read_into(STATE.snap[0][k as usize].bytes_mut());
        STATE.snap_ok.set_at2(0, k as usize, i32::from(ok));
    }
    for i in 0..PCTL_WORDS {
        let at = c_api::pctl_offset(i as u32);
        if k == 1 || !pctl_slot1_only(at) {
            let value = word_get(STATE.pctl.bytes_mut(), row + i + 1);
            controller.offset(usize::from(at)).store_plain::<u64>(value);
        }
    }
    if k as usize <= SLOTS {
        let ok = controller.read_into(STATE.snap[1][k as usize].bytes_mut());
        STATE.snap_ok.set_at2(1, k as usize, i32::from(ok));
    }
}

/// Slot k's seat flags written back into pilot_slots (pjoin_seat_unpack).
pub fn seat_unpack(k: u32) {
    let flags = &STATE.seat_flags.bytes_mut()[k as usize * SEAT_FLAG_BYTES..][..SEAT_FLAG_BYTES];
    c_api::set_slot_authority(k, flags[0]);
    c_api::set_slot_assist(k, 0, flags[1]);
    c_api::set_slot_assist(k, 1, flags[2]);
    c_api::set_slot_agent_mode(k, flags[3]);
    c_api::set_slot_no_highway(k, flags[4]);
    c_api::set_slot_throttle_bits(k, u32::from_le_bytes(flags[5..9].try_into().expect("4 bytes")));
    c_api::set_slot_length(k, u32::from_le_bytes(flags[9..13].try_into().expect("4 bytes")));
}
