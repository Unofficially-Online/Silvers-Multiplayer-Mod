//! The pins: SpeakNextLine's block and the lipsync block with their sites read as X4's own bytes; the ticker and
//! OnSpeakFinished ranges with speech_local's re-pointed calls read as X4's calls; the text duration function.
use x4::data::{body_class, entity_speak_data, text};
use x4::facts::Function;
use x4::require::pin_ok;
use x4::{image, mem};

use super::duration;
use super::state::STATE;
use super::types::{
    CALL_BYTES, LIPSYNC_ORIGINAL, LIPSYNC_PATCHED, LIPSYNC_SITE, MUTE_ORIGINAL, MUTE_PATCHED, MUTE_SITE,
    RANGE_CAPACITY, SITES, TIMER_ORIGINAL, TIMER_PATCHED, TIMER_SITE,
};

/// SpeakNextLine's pinned block (C's SPEAK_TIMER_BLOCK, _SIZE, _SHA).
const TIMER_BLOCK: &Function = &entity_speak_data::proposed::pin::SPEAK_NEXT_LINE_BLOCK;
/// The lipsync pinned block (C's SPEAK_LIPSYNC_BLOCK, _SIZE, _SHA).
const LIPSYNC_BLOCK: &Function = &body_class::pin::START_LIPSYNC_ANIM_DURATION_BLOCK;

/// The site word at `site` inside `copy` (a block starting at `block`) set back to `original` when it holds
/// `original` or `patched`; false (copy unchanged) for any other word.
fn site_unpatch(copy: &mut [u8], block: u32, site: u32, original: u16, patched: u16) -> bool {
    let at = (site - block) as usize;
    let word = u16::from_le_bytes([copy[at], copy[at + 1]]);
    if word != original && word != patched {
        return false;
    }
    copy[at..at + 2].copy_from_slice(&original.to_le_bytes());
    true
}

/// SpeakNextLine's block, with the timer and mute sites read as X4's own bytes (C's speak_timer_block_ok).
pub fn timer_block_verify() -> bool {
    let mut copy = [0u8; TIMER_BLOCK.size as usize];
    if !image::address(TIMER_BLOCK.rva).read_slice(&mut copy) {
        return false;
    }
    if !duration::unpatch(&mut copy, TIMER_BLOCK.rva) {
        return false;
    }
    if !site_unpatch(&mut copy, TIMER_BLOCK.rva, TIMER_SITE, TIMER_ORIGINAL, TIMER_PATCHED) {
        return false;
    }
    if !site_unpatch(&mut copy, TIMER_BLOCK.rva, MUTE_SITE, MUTE_ORIGINAL, MUTE_PATCHED) {
        return false;
    }
    mem::hash_ok(&copy, TIMER_BLOCK.sha())
}

/// The pinned range `pin`, with every call speech_local holds exactly as patched inside it read as X4's call
/// (C's speak_timer_range_ok).
pub fn range_verify(pin: &Function) -> bool {
    let mut copy = [0u8; RANGE_CAPACITY];
    let (rva, size) = (pin.rva, pin.size);
    if size as usize > RANGE_CAPACITY || !image::address(rva).read_slice(&mut copy[..size as usize]) {
        return false;
    }
    let sites = STATE.sites.get();
    for site in &sites[..SITES] {
        let at = site.rva;
        // C's unsigned arithmetic: `at >= rva && at + 5u <= rva + size`.
        if site.on != 0 && at >= rva && at.wrapping_add(CALL_BYTES as u32) <= rva.wrapping_add(size) {
            let offset = (at - rva) as usize;
            if copy[offset..offset + CALL_BYTES] == site.patched {
                copy[offset..offset + CALL_BYTES].copy_from_slice(&site.original);
            }
        }
    }
    mem::hash_ok(&copy[..size as usize], pin.sha())
}

/// The lipsync block, with its site read as X4's own bytes (C's speak_lipsync_block_ok).
pub fn lipsync_block_verify() -> bool {
    let mut copy = [0u8; LIPSYNC_BLOCK.size as usize];
    if !image::address(LIPSYNC_BLOCK.rva).read_slice(&mut copy) {
        return false;
    }
    if !site_unpatch(&mut copy, LIPSYNC_BLOCK.rva, LIPSYNC_SITE, LIPSYNC_ORIGINAL, LIPSYNC_PATCHED) {
        return false;
    }
    mem::hash_ok(&copy, LIPSYNC_BLOCK.sha())
}

/// Both blocks; the ticker's three ranges and OnSpeakFinished without the words others patch; the duration
/// function, in C's order (C's speak_timer_pins).
pub fn pins_verify() -> bool {
    timer_block_verify()
        && lipsync_block_verify()
        && range_verify(&entity_speak_data::function::TICK_HEAD)
        && range_verify(&entity_speak_data::proposed::pin::TICK_MIDDLE)
        && range_verify(&entity_speak_data::proposed::pin::TICK_TAIL)
        && range_verify(&entity_speak_data::proposed::pin::ON_SPEAK_FINISHED_BODY)
        && pin_ok(&text::proposed::pin::DURATION_WHOLE)
}
