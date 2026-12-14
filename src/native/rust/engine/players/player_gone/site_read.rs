//! The sites as they stand (C's pgone_stub, pgone_rel_to, pgone_site_state).
use x4::{Address, image, patch};

use super::state::STATE;
use super::types::{BEFORE, CALL, CALL_BYTES, HEAD, LEA_RCX, MID, SITES, STUB, SiteState};

/// Site `i`'s call in the running image.
pub fn site(i: usize) -> Address {
    image::address(SITES[i].rva)
}

/// Stub `i` on the page (C's pointer arithmetic, also on a null page).
pub fn stub(i: usize) -> Address {
    let page = STATE.stubs.get().map_or(0, |page| page.as_c() as usize);
    Address::new(page.wrapping_add(STUB as usize * i))
}

/// The rel32 site `i`'s call needs to reach `target` (cut to 32 bits as C's cast).
pub fn rel_to(i: usize, target: Address) -> i32 {
    patch::rel32(site(i), target) as i32
}

/// X4's call, ours, or anything else (also when the code before it is not the expected code or unreadable).
pub fn site_state(i: usize) -> SiteState {
    let mut now = [0u8; BEFORE as usize + CALL_BYTES];
    if !image::address(SITES[i].rva - BEFORE).read_into(&mut now) {
        return SiteState::Other;
    }
    if now[..9] != HEAD || now[9..12] != LEA_RCX || now[16..24] != MID || now[24] != CALL {
        return SiteState::Other;
    }
    let d = i32::from_le_bytes([now[25], now[26], now[27], now[28]]);
    if d == rel_to(i, image::address(x4::data::player::proposed::function::HAND_OBJECTS.rva)) {
        return SiteState::X4s;
    }
    if STATE.stubs.get().is_some() && d == rel_to(i, stub(i)) { SiteState::Ours } else { SiteState::Other }
}
