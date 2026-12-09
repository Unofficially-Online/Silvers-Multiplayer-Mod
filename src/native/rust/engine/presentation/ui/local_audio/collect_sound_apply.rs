//! X4's collect sound played with X4's own arguments (the sound manager, the "collect_drop" id, no emitter).
use x4::Address;
use x4::data::{hash, sound};

use super::c_api;
use super::state::STATE;
use super::types::COLLECT_SOUND_NAME;

/// The collect sound's id: X4's FNV over "collect_drop" (64-bit products, FNV-1 32-bit constants, each byte
/// sign-extended, as X4 does) (C: laud_collect_id).
pub fn collect_id() -> u64 {
    let mut id = u64::from(hash::proposed::FNV_OFFSET_BASIS);
    for &byte in COLLECT_SOUND_NAME {
        id = id.wrapping_mul(u64::from(hash::proposed::FNV_PRIME)) ^ (byte as i8 as i64 as u64);
    }
    id
}

/// X4's collect sound with X4's own arguments; 0 when the sound manager is unreadable (C: laud_collect_play).
pub fn play() -> u64 {
    let id = collect_id();
    let minus_one = (-1.0f64).to_bits();
    let functions = STATE.functions.get();
    let manager = match functions.sound_manager.read::<usize>() {
        Some(manager) => Address::new(manager),
        None => return 0,
    };
    c_api::sound_start(
        manager,
        &id,
        functions.sound_none,
        minus_one,
        u64::from(sound::proposed::COLLECT_DROP_STOCK_ARGUMENT),
    )
}
