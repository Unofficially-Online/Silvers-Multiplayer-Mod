//! A site's place, length and bytes: X4's (an inline owner call, or the call of IsPlayerOwned / PostEvent) or
//! ours (the call of its stub, a nop to the end of an inline question).
use x4::data::{component, event_source};
use x4::{Address, image, patch};

use super::c_api;
use super::state::STATE;
use super::types::{BLOCK, CALL, CALL_BYTES, INLINE_BYTES, NOP, QUESTIONS, STUB_BYTES};

/// Site i's 9.00 RVA, the questions first, then the posts (fnot_site_rva).
pub fn site_rva(i: u32) -> u32 {
    if i < QUESTIONS { c_api::question_rva(i) } else { c_api::post_rva(i - QUESTIONS) }
}

/// Site i is an inline question (`call [rax+0x1620]`, 6 bytes), not a call.
fn is_inline(i: u32) -> bool {
    i < QUESTIONS && c_api::question_is_call(i) == 0
}

/// Site i's length: 6 for an inline question, else 5 (fnot_site_size).
pub fn site_size(i: u32) -> u32 {
    if is_inline(i) { INLINE_BYTES as u32 } else { CALL_BYTES }
}

/// Site i's bytes: X4's (`ours` false) or the call of its stub; byte 6 a nop (fnot_site_bytes).
pub fn site_bytes(i: u32, ours: bool) -> [u8; INLINE_BYTES] {
    let rva = site_rva(i);
    if is_inline(i) && !ours {
        return c_api::inline_original();
    }
    let to = if ours {
        STATE.page.get().offset((STUB_BYTES * i) as usize)
    } else if i < QUESTIONS {
        image::address(component::proposed::function::IS_PLAYER_OWNED.rva)
    } else {
        image::address(event_source::function::POST_EVENT.rva)
    };
    let call = patch::call_bytes(patch::rel32(image::address(rva), to));
    debug_assert_eq!(call[0], CALL);
    [call[0], call[1], call[2], call[3], call[4], NOP]
}

/// Site i crosses a 16-byte block, so it cannot be swapped by compare-and-swap (fnot_crossing).
pub fn crossing(i: u32) -> bool {
    let rva = site_rva(i);
    ((rva + site_size(i) - 1) & !(BLOCK - 1)) != (rva & !(BLOCK - 1))
}

/// Site i's bytes in X4's code now (C's plain memcpy of its length; the rest zero).
pub fn site_now(i: u32) -> [u8; INLINE_BYTES] {
    let at = image::address(site_rva(i));
    if site_size(i) == CALL_BYTES {
        let b = at.load_plain::<[u8; CALL_BYTES as usize]>();
        [b[0], b[1], b[2], b[3], b[4], 0]
    } else {
        at.load_plain::<[u8; INLINE_BYTES]>()
    }
}

/// Site i's address in the running image.
pub fn site_at(i: u32) -> Address {
    image::address(site_rva(i))
}
