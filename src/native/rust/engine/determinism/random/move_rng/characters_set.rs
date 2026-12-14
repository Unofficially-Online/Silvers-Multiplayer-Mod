//! The character map: an ask inside a body's Move records (character, that body); a character two bodies asked
//! about is marked ambiguous (C's bclk_char_note).
use x4::Ordering;

use super::c_api;
use super::notes_find::motion_key;
use super::state::STATE;
use super::types::{AMBIGUOUS, CHARS, CharacterBody, GOLDEN, PROBES};

/// The first probe slot of a character key.
pub fn character_slot(key: u32) -> usize {
    c_api::lockstep_mix(u64::from(key).wrapping_mul(GOLDEN)) as u32 as usize & (CHARS - 1)
}

/// Record that body `npc` asked about `character` (C's bclk_char_note).
pub fn character_set(character: u64, npc: u64) {
    let chars = &STATE.clock.chars;
    let key = motion_key(character);
    let first = character_slot(key);
    for n in 0..PROBES {
        let at = (first + n) & (CHARS - 1);
        let mut slot = chars.at(at);
        if slot.used != 0 && slot.character == key {
            let alt = c_api::body_alt();
            if alt != 0 && slot.npc == alt {
                // The same body, now with its portable ID.
                slot.npc = npc;
            }
            if slot.npc != npc && slot.npc != AMBIGUOUS {
                slot.npc = AMBIGUOUS;
                STATE.clock.ambiguous.fetch_add(1, Ordering::SeqCst);
            }
            chars.set_at(at, slot);
            return;
        }
        if slot.used == 0 {
            chars.set_at(at, CharacterBody { used: 1, character: key, npc });
            return;
        }
    }
}
