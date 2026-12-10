//! The walking bank's hash for the tick's receipt: the bank without this client's own bytes, then X4's player's
//! first-person flag.
use x4::data::{player, walking_bank};

use super::state::STATE;
use super::types::{FootState, HASH_DOMAIN, HASH_PRIME, NEGATIVE_ZERO_BITS};
use super::{at, base, canonical_player};

/// The bank's size in bytes.
pub const BANK_BYTES: usize = walking_bank::proposed::SIZE as usize;

/// The bank's bytes; None when unreadable or before arming.
pub fn bank_read() -> Option<[u8; BANK_BYTES]> {
    if base().is_null() {
        return None;
    }
    let mut bank = [0u8; BANK_BYTES];
    if !at(walking_bank::global::INSTANCE.rva).read_into(&mut bank) {
        return None;
    }
    Some(bank)
}

/// The bank's offset of one of its globals.
fn bank_offset(rva: u32) -> usize {
    (rva - walking_bank::global::INSTANCE.rva) as usize
}

/// This client's own bytes cleared: the seat count and its own context requests (K1).
pub fn bank_clear_own(bank: &mut [u8; BANK_BYTES]) {
    let counter = bank_offset(walking_bank::global::SEAT_COUNT.rva);
    bank[counter..counter + 4].fill(0);
    bank[bank_offset(walking_bank::global::CONTEXTS_REQUESTED.rva)] = 0;
}

/// The walking bank's hash without this client's own bytes, then the player's first-person flag; 0 unreadable
/// (pfoot_bank_hash).
pub fn bank_hash() -> u64 {
    let Some(mut bank) = bank_read() else { return 0 };
    bank_clear_own(&mut bank);
    // The two look values: a negative zero is a zero (a menu on slot 1's client passes -0.0).
    for look in [walking_bank::global::LOOK_YAW.rva, walking_bank::global::LOOK_PITCH.rva] {
        let at_look = bank_offset(look);
        let bits = u32::from_le_bytes(bank[at_look..at_look + 4].try_into().expect("four bytes"));
        if bits == NEGATIVE_ZERO_BITS {
            bank[at_look..at_look + 4].fill(0);
        }
    }
    let mut hash = HASH_DOMAIN;
    for byte in bank {
        hash ^= u64::from(byte);
        hash = hash.wrapping_mul(HASH_PRIME);
    }
    if let Some(flag) = canonical_player()
        .and_then(|player_object| player_object.offset(player::proposed::FIRST_PERSON_CONTROLS).read::<u8>())
    {
        hash ^= u64::from(flag);
        hash = hash.wrapping_mul(HASH_PRIME);
    }
    hash | 1
}

/// The tick's receipt part after the replay: hashed while slot 1 walks or its context is on (pfoot_frame).
pub fn frame() {
    let state = STATE.state.get();
    let on = STATE.on.is_set();
    let flag = (state.value() & 3) | if on { 4 } else { 0 } | if state == FootState::POST { 8 } else { 0 };
    STATE.frame_flag.set(flag as u8);
    STATE.frame_hash.set(if on || state != FootState::SEATED { bank_hash() } else { 0 });
}
