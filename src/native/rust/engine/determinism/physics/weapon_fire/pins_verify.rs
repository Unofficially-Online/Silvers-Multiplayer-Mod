//! The pins: the per-shot function's first 272 bytes and the fire loop's slot-998 call (C's wfire_pins).
use x4::data::weapon;
use x4::require;

/// Both pinned blocks are the ones the module was written for, the shot function first (C's wfire_pins).
pub fn pins_verify() -> bool {
    require::pin_ok(&weapon::proposed::pin::MAKE_SHOT_HEAD)
        && require::pin_ok(&weapon::proposed::pin::FIRE_SHOT_LOOP)
}
