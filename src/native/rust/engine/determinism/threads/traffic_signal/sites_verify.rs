//! The sites are X4's (the arm's pins) and still ours (every tick) (C: tsig_view_ok, tsig_site_ok, tsig_check).
use x4::data::component::global::VIEW_CACHE_NO_READERS_EVENT;
use x4::data::component_view_cache::global::READERS;
use x4::{Address, CText, image};

use super::c_api;
use super::state::STATE;
use super::types::{CALL, CALL_HEAD, SITES, VIEW, VIEW_SHORT};

/// The byte at `p + k` (a plain read of X4's code, as C's).
fn byte(p: Address, k: usize) -> u8 {
    p.offset(k).load_plain::<u8>()
}

/// The rel32 at `p + k` (a plain read, as C's memcpy).
fn rel(p: Address, k: usize) -> isize {
    p.offset(k).load_plain::<i32>() as isize
}

/// `p + n + d` as C's pointer arithmetic.
fn target(p: Address, n: usize, d: isize) -> usize {
    p.value().wrapping_add(n).wrapping_add_signed(d)
}

/// A release of the view caches' lock in front of the call at `at`: lock xadd [count],r32; cmp r32,1; jne (short
/// for `before` 20, else long); mov rcx,[event] ending at `at`.
pub fn view_ok(at: Address, before: usize) -> bool {
    let mut p = Address::new(at.value().wrapping_sub(before));
    if byte(p, 0) != 0xf0 || byte(p, 1) != 0x0f || byte(p, 2) != 0xc1 || (byte(p, 3) & 0xc7) != 0x05 {
        return false;
    }
    let r = (byte(p, 3) >> 3) & 7;
    if target(p, 8, rel(p, 4)) != image::address(READERS.rva).value() {
        return false;
    }
    p = p.offset(8);
    if byte(p, 0) != 0x83 || byte(p, 1) != (0xf8 | r) || byte(p, 2) != 1 {
        return false;
    }
    p = p.offset(3);
    if before == VIEW_SHORT {
        if byte(p, 0) != 0x75 || byte(p, 1) != 13 {
            return false;
        }
        p = p.offset(2);
    } else {
        if byte(p, 0) != 0x0f || byte(p, 1) != 0x85 {
            return false;
        }
        p = p.offset(6); // the long one goes past more than the call
    }
    let d = rel(p, 3);
    byte(p, 0) == 0x48
        && byte(p, 1) == 0x8b
        && byte(p, 2) == 0x0d
        && target(p, 7, d) == image::address(VIEW_CACHE_NO_READERS_EVENT.rva).value()
        && p.offset(7) == at
}

/// Site i is X4's: the release in front of a call through an import that holds `set_event`.
pub fn site_ok(i: usize, set_event: Address) -> bool {
    let at = image::address(c_api::site_rva(i));
    let before = c_api::site_before(i);
    let release_ok = if c_api::site_lock(i) == VIEW {
        view_ok(at, before)
    } else {
        let p = Address::new(at.value().wrapping_sub(before));
        (0..before).all(|k| byte(p, k) == c_api::site_byte(i, k))
    };
    if !release_ok || byte(at, 0) != CALL_HEAD[0] || byte(at, 1) != CALL_HEAD[1] {
        return false;
    }
    let import = Address::new(target(at, CALL, rel(at, 2)));
    import.read::<usize>().is_some_and(|held| held != 0 && held == set_event.value())
}

/// Every gate tick: a site that is no longer ours is counted once (no stop); its calls are whoever's they are.
pub fn check() {
    if !STATE.installed.is_set() || !STATE.intact.is_set() {
        return;
    }
    let patched = STATE.patched.get();
    for (i, bytes) in patched.iter().enumerate().take(SITES) {
        if !image::bytes_are(c_api::site_rva(i), bytes) {
            STATE.intact.set(false);
            STATE.stage.set(CText::of(c"site_changed"));
            STATE.failures.set(STATE.failures.get().wrapping_add(1));
            return;
        }
    }
}
