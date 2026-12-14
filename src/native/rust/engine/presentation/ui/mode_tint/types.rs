//! The activities (modes) the module tints for, and their colours.
use x4::data;

/// The number of activities: 0 X4's reset, 1 travel drive, 2 long-range scan, 3 scan mode.
pub const MODES: u32 = 4;

/// The reset activity: X4's default tint and HUD colours.
pub const RESET: i32 = 0;

/// Each activity's ARGB colour as X4 9.00's colour data has it, before the colour-blind transform (none: reset).
pub static MODE_ARGB: [u32; MODES as usize] = [
    0,
    data::colour_map::proposed::PLAYERACTIVITY_TRAVEL,
    data::colour_map::proposed::PLAYERACTIVITY_LONG_RANGE_SCAN,
    data::colour_map::proposed::PLAYERACTIVITY_SCAN,
];
