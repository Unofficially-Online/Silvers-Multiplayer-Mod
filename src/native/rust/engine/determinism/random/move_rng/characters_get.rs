//! The body a character belongs to, by the character map (C's bclk_char_npc, bclk_play_npc).
use super::c_api;
use super::characters_set::character_slot;
use super::notes_find::motion_key;
use super::state::STATE;
use super::types::{AMBIGUOUS, CHARS, PROBES};

/// The body that asked about `character`; 0: none or ambiguous (C's bclk_char_npc).
pub fn character_body_get(character: u64) -> u64 {
    let chars = &STATE.clock.chars;
    let key = motion_key(character);
    let first = character_slot(key);
    for n in 0..PROBES {
        let slot = chars.at((first + n) & (CHARS - 1));
        if slot.used == 0 {
            return 0;
        }
        if slot.character == key {
            return if slot.npc == AMBIGUOUS { 0 } else { slot.npc };
        }
    }
    0
}

/// The body a play belongs to: the Move's own, or (sim: in the simulation's scope, outside any Move) the body
/// whose Move asked about the character; 0: none. `outside` says the second case. Tests only (C keeps it unused).
pub fn play_body_get(character: u64, sim: bool, outside: &mut i32) -> u64 {
    *outside = 0;
    if c_api::inside() != 0 {
        return c_api::body_npc();
    }
    if !sim {
        return 0;
    }
    let npc = character_body_get(character);
    *outside = i32::from(npc != 0);
    npc
}
