//! Fire inputs refused while live still set the record's trigger bits: the held state of the primary (0..3) and
//! secondary (4..7) fire inputs, cleared when SPACE leaves.
use super::c_api::*;
use super::types::{KIND_RANGE, KIND_STATE};

/// The fire states by latch: primary, primary at cursor, then secondary, secondary at cursor (-1: none).
const STATES: [i32; 8] = [0x18, 0x30, -1, -1, 0x19, 0x31, -1, -1];
/// The fire ranges by latch (-1: none).
const RANGES: [i32; 8] = [-1, -1, 0x11, 0x13, -1, -1, 0x12, 0x14];

/// pnat_fire_input(kind, id, held): the latch of this fire input set to held.
pub fn latch(kind: u32, id: i32, held: i32) {
    for i in 0..8 {
        let fire = if kind == KIND_STATE {
            STATES[i]
        } else if kind == KIND_RANGE {
            RANGES[i]
        } else {
            -1
        };
        if id == fire {
            set_fire_held(i as u32, u8::from(held != 0));
        }
    }
}

/// pnat_fire_buttons: the record's trigger bits from the latches: bit 0 primary, bit 2 secondary.
pub fn buttons() -> u8 {
    let mut b = 0u8;
    for i in 0..4 {
        if fire_held(i) != 0 {
            b |= 1;
        }
    }
    for i in 4..8 {
        if fire_held(i) != 0 {
            b |= 4;
        }
    }
    b
}
