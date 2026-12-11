//! The solver call site in PlayerController's integration: who holds it, its swap by compare-and-swap, the view of
//! X4's bytes other modules' pins see, and the pins (C: osolv_rel, osolv_site, osolv_swap, osolv_overlaps,
//! osolv_unpatch_copy, osolv_pins).
use x4::data::{motion_solver, player_controller, velocity_controller};
use x4::patch::call_bytes;
use x4::require::pin_ok;

use super::c_api;
use super::state::STATE;

/// The call site's address now (C's X4P(OSOLV_SITE)).
pub fn site_address() -> usize {
    x4::image::address(player_controller::site::INTEGRATE_CALL_SOLVE.rva).value()
}

/// X4's solver's address now (C's X4P(OSOLV_TARGET)).
pub fn target_address() -> usize {
    motion_solver::function::SOLVE.entry().value()
}

/// The stub page's address, 0 when none.
pub fn page_address() -> usize {
    STATE.page.get().and_then(|page| page.address_at(0)).map_or(0, |start| start.value())
}

/// The call's rel32 to `target` (C's osolv_rel: the difference cut to 32 bits).
pub fn rel(target: usize) -> i32 {
    (target as isize).wrapping_sub(site_address() as isize + 5) as i32
}

/// 0 X4's call, 1 ours, -1 anything else; read raw (a guarded read shows the view) (C's osolv_site).
pub fn site_state() -> i32 {
    let now = x4::image::address(player_controller::site::INTEGRATE_CALL_SOLVE.rva).load_plain::<[u8; 5]>();
    if now == call_bytes(i64::from(rel(target_address()))) {
        return 0;
    }
    let page = page_address();
    if page != 0 && now == call_bytes(i64::from(rel(page))) { 1 } else { -1 }
}

/// The call's displacement from one target to another by view_points' compare-and-swap (C's osolv_swap).
pub fn swap(expected: usize, value: usize) -> bool {
    c_api::swap_call_rel(rel(expected).to_le_bytes(), rel(value).to_le_bytes())
}

/// `bytes` bytes at `source` cover part of our displacement (C's osolv_overlaps).
pub fn overlaps(source: usize, bytes: usize) -> bool {
    if !STATE.switches.installed.is_set() || !c_api::image_loaded() || source == 0 {
        return false;
    }
    let s = site_address() + 1;
    s < source.wrapping_add(bytes) && s + 4 > source
}

/// X4's displacement put into a copy of `bytes` bytes read at `source`, where it covers ours (C's
/// osolv_unpatch_copy).
pub fn unpatch_copy(source: usize, copy: &mut [u8]) {
    let bytes = copy.len();
    if !overlaps(source, bytes) {
        return;
    }
    let rel = rel(target_address()).to_le_bytes();
    let s = site_address() + 1;
    for (k, byte) in rel.iter().enumerate() {
        if s + k >= source && s + k < source.wrapping_add(bytes) {
            copy[s + k - source] = *byte;
        }
    }
}

/// PlayerController's integration, the solver and the velocity request are X4's, byte for byte (C's
/// osolv_pins).
pub fn pins() -> bool {
    pin_ok(&player_controller::proposed::pin::INTEGRATE_WHOLE)
        && pin_ok(&motion_solver::proposed::pin::SOLVE_WHOLE)
        && pin_ok(&velocity_controller::function::REQUEST)
}
