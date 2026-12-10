//! The trigger a slot wants this tick: its record's (the record mode), a schedule (the script mode), or the stock
//! path's captured trigger.
use x4::Address;

use super::c_api;
use super::state::STATE;
use super::types::{SCRIPT_CYCLE_TICKS, SCRIPT_FIRING_TICKS, SCRIPT_SLOT_STAGGER_TICKS, mode};

/// The trigger slot `slot` (1-based; `slot_record` its pilot_slot) wants at `tick`: 1 or 0 (pfire_wanted).
pub fn wanted(slot_record: Address, slot: u32, tick: u64) -> u8 {
    if c_api::slot_silent(slot, tick) {
        return 0; // absent (hot join): no trigger before its first record
    }
    if STATE.mode.get() == mode::SCRIPT {
        let mask = STATE.script_mask.get();
        let fires = mask == 0 || (mask >> (slot - 1)) & 1 != 0;
        return u8::from(
            fires && tick >= c_api::pilot_start() && {
                // C's unsigned slot * 7 (32 bits), then the 64-bit sum
                let stagger = u64::from(slot.wrapping_mul(SCRIPT_SLOT_STAGGER_TICKS));
                tick.wrapping_sub(c_api::pilot_start()).wrapping_add(stagger) % SCRIPT_CYCLE_TICKS
                    < SCRIPT_FIRING_TICKS
            },
        );
    }
    if c_api::stock_slot(slot) {
        return u8::from(c_api::stock_fire_tick(slot - 1) == tick && c_api::stock_fire_on(slot - 1));
    }
    u8::from(
        c_api::slot_driving(slot_record)
            && c_api::slot_fire_button(slot_record)
            && !c_api::slot_travel(slot_record),
    )
}
