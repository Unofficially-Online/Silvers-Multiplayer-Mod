//! The modes, the seven ship classes' vtables, the slot, our seed domain.
use x4::data::{ship, ship_extra_large, ship_extra_small, ship_large, ship_medium, ship_small, space_suit};

/// The wrapper is not armed (C: SS_OFF).
pub const MODE_OFF: i32 = 0;
/// X4's start runs on a private word (C: SS_SPLIT).
pub const MODE_SPLIT: i32 = 1;
/// X4's start keeps the caller's word; the draws are counted (C: SS_OBSERVE).
pub const MODE_OBSERVE: i32 = 2;
/// The ship classes whose start slot is swapped (C: SS_VTABLES).
pub const VTABLE_COUNT: usize = 7;
/// Their vtables, in C's order (ss_vtables): ship, XS, S, M, L, XL, the space suit.
pub const VTABLES: [u32; VTABLE_COUNT] = [
    ship::global::VTABLE.rva,
    ship_extra_small::global::VTABLE.rva,
    ship_small::global::VTABLE.rva,
    ship_medium::global::VTABLE.rva,
    ship_large::global::VTABLE.rva,
    ship_extra_large::global::VTABLE.rva,
    space_suit::global::SPACESUIT_VTABLE.rva,
];
/// The start's slot in those vtables (start_own_sounds, slot 1143), in bytes (C: SS_SLOT).
pub const SLOT_OFFSET: usize = ship::slot::START_OWN_SOUNDS.offset();
/// Our seed domain "X4LSSDND" (C: SS_DOMAIN).
pub const SEED_DOMAIN: u64 = 0x5834_4c53_5344_4e44;
/// actor_all's answer for a word it cannot reach in its window.
pub const DRAWS_UNKNOWN: u32 = u32::MAX;
