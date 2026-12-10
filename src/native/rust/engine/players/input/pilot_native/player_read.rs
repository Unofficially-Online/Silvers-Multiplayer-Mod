//! The live flag, X4's player object and the test of a flight-control window, read where the hooks need them
//! (any thread X4 calls on).
use x4::Address;

use super::c_api::*;
use super::load_byte;
use super::types::{AUTOPILOT, FLIGHT, HIGHWAY};

/// pnat_is_live: the pieces are switched on (C's interlocked (0, 0) read of pnat_live).
pub fn is_live() -> bool {
    live_now() != 0
}

/// pnat_player: X4's player object from the universe (X4's stand-in record when there is no universe); NULL when
/// a read fails.
pub fn player() -> Address {
    let Some(universe) = universe_global().read::<usize>().map(Address::new) else {
        return Address::NULL;
    };
    let at = if universe.is_null() { universe_none_player() } else { universe_player_at(universe) };
    at.read::<usize>().map_or(Address::NULL, Address::new)
}

/// pnat_player_quiet: the player's flight assist is not suspended and no player activity runs (X4's throttle and
/// its PlayerController update then reach neither the engine reset nor the activity stop).
pub fn player_quiet() -> bool {
    let player = player();
    !player.is_null()
        && assist_suspended_at(player).read::<u8>().is_some_and(|suspended| suspended == 0)
        && activity_at(player).read::<i32>().is_some_and(|activity| activity == 0)
}

/// pnat_window_ok: a flight-control window may open: live, no flight control, no autopilot, no highway, the
/// player quiet.
pub fn window_ok() -> bool {
    is_live()
        && load_byte(&FLIGHT) == 0
        && x4::image::load_value_in::<u64>(base(), &AUTOPILOT) == 0
        && load_byte(&HIGHWAY) == 0
        && player_quiet()
}
