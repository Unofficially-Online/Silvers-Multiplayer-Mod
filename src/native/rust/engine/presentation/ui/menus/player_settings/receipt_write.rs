//! The faction family's receipt parts: ;P (each slot's own values, short) and ;w (X4's player's own waits,
//! reservation and level while a scope holds a slot's values).
use x4::{Address, Row};

use super::state::STATE;
use super::types::{AT_CLOTHING, AT_LEVEL, AT_PAINT, AT_RESERVE, AT_WAITS, AT_WARES, ID_MAX, PLAYER_SLOTS};
use super::world_read::{fnv32, logo, theme_id, u32_at, u64_at, word_at};

/// A text's FNV-1a 32, 0 for an empty one.
fn short_form(text: &[u8]) -> u32 {
    if text.is_empty() { 0 } else { fnv32(text) }
}

/// ;P<k>:<flags>.<level>.<wares>.<paint>.<clothing>.<logo><personal>,.. for slots 2..N, x when not in use
/// (pss_frame_text): a slot's own values only.
pub fn frame_text(row: &mut Row<'_>) {
    row.append_text(";P");
    let mut k = 2usize;
    while k <= c_api_slot_count() && k <= PLAYER_SLOTS && row.fits() && !row.is_empty() {
        let slot = &STATE.slots[k];
        row.append_text(if k > 2 { "," } else { "" });
        if slot.used.get() == 0 {
            row.append_uint(k as u32).append_text(":x");
            k += 1;
            continue;
        }
        let values = slot.values.get();
        let (mut paint, mut clothing, mut logo_file) = ([0u8; ID_MAX], [0u8; ID_MAX], [0u8; 160]);
        let paint_length = theme_id(word_at(&values, AT_PAINT), &mut paint);
        let clothing_length = theme_id(word_at(&values, AT_CLOTHING), &mut clothing);
        let (logo_length, personal) = logo(Address::new(slot.faction.get().value()), &mut logo_file);
        row.append_uint(k as u32)
            .append_text(":")
            .append_uint(u32::from(values[AT_WAITS] != 0))
            .append_uint(u32::from(values[AT_WAITS + 1] != 0))
            .append_uint(u32::from(values[AT_RESERVE] != 0))
            .append_text(".")
            .append_hex_digits(u32_at(&values, AT_LEVEL), 8)
            .append_text(".")
            .append_u64(u64_at(
                &values,
                AT_WARES + x4::data::ware_vector::proposed::PLAYER_ILLEGAL_WARES_SIZE,
            ))
            .append_text(".")
            .append_hex_digits(short_form(&paint[..paint_length]), 8)
            .append_text(".")
            .append_hex_digits(short_form(&clothing[..clothing_length]), 8)
            .append_text(".")
            .append_hex_digits(short_form(&logo_file[..logo_length]), 8)
            .append_uint(u32::from(personal));
        k += 1;
    }
}

/// The slots in the session now (pilot_slot_count).
fn c_api_slot_count() -> usize {
    super::c_api::slot_count() as usize
}

/// The ;w part's values while a scope holds a slot's values in X4's player's fields: X4's own waits, reservation
/// and loadout level, saved; None without a scope, so the fields are X4's (pss_entity_own).
pub fn entity_own() -> Option<([u8; 3], u32)> {
    let swap = &STATE.swap;
    if STATE.armed.get() == 0 || swap.slot.get() == 0 || swap.player.get().is_null() {
        return None;
    }
    let saved = swap.saved.get();
    Some(([saved[AT_WAITS], saved[AT_WAITS + 1], saved[AT_RESERVE]], u32_at(&saved, AT_LEVEL)))
}
