//! What the two rules answer, and the route's callers the pins check.
use x4::data::{map, mission_manager};

/// No rule holds: the allocation stays on the list the site table chose.
pub const RULE_NONE: u32 = 0;
/// An MD frame of the Guidance script is open on the UI thread.
pub const RULE_MD: u32 = 1;
/// The stack holds the guidance route's return from the galaxy route search.
pub const RULE_ROUTE: u32 = 2;

/// The encoded "module." prefix of a static cue of the Guidance script (C's glocal_module, without its NUL).
pub const MODULE_PREFIX: &[u8] = b"Guidance.";

/// The five calls of the guidance route: the map's three, the mission manager's objective route's two.
pub const ROUTE_CALLERS: [u32; 5] = [
    map::proposed::GUIDANCE_ROUTE_CALL_FIRST,
    map::proposed::GUIDANCE_ROUTE_CALL_SECOND,
    map::proposed::GUIDANCE_ROUTE_CALL_THIRD,
    mission_manager::proposed::GUIDANCE_ROUTE_CALL_FIRST,
    mission_manager::proposed::GUIDANCE_ROUTE_CALL_SECOND,
];
