//! The checks: whether every site is X4's or ours, the posts' pins (once), our stubs as written. Reads only.

use super::c_api;
use super::sites_encode::{site_bytes, site_now, site_size};
use super::state::STATE;
use super::types::{INT3, JUMP_HEAD, POSTS, SITES, STUB_BYTES};

/// 0 every site X4's, 1 every site ours, -1 anything else (fnot_state; raw bytes: read_local shows X4's).
pub fn state() -> i32 {
    let mut all = [true, true];
    for i in 0..SITES {
        let now = site_now(i);
        let size = site_size(i) as usize;
        for ours in [false, true] {
            if ours && STATE.page.get().is_null() {
                all[1] = false;
                continue;
            }
            if now[..size] != site_bytes(i, ours)[..size] {
                all[usize::from(ours)] = false;
            }
        }
    }
    if all[0] {
        0
    } else if all[1] {
        1
    } else {
        -1
    }
}

/// Every post's pin holds; checked once (fnot_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        STATE.pins_checked.set(1);
        for i in 0..POSTS {
            if c_api::post_pin_holds(i) == 0 {
                STATE.pins_checked.set(-1);
            }
        }
    }
    STATE.pins_checked.get() == 1
}

/// Stub i's 16 bytes: `jmp [rip+0]`, its function, int3 (fnot_write_stubs' bytes).
pub fn stub_bytes(i: u32) -> [u8; STUB_BYTES as usize] {
    let mut stub = [INT3; STUB_BYTES as usize];
    stub[..JUMP_HEAD.len()].copy_from_slice(&JUMP_HEAD);
    stub[JUMP_HEAD.len()..JUMP_HEAD.len() + 8].copy_from_slice(&c_api::target_value(i).to_le_bytes());
    stub
}

/// Our page holds every stub as written (fnot_stubs_intact).
pub fn stubs_intact() -> bool {
    let Some(page) = c_api::code_page() else {
        return false;
    };
    (0..SITES).all(|i| page.holds(STUB_BYTES * i, &stub_bytes(i)))
}
