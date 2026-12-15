//! The gate's own patch sites: the frame call's word, FrameTick's fixed dt (its movie-capture branch made a
//! nop and 1/hz in its dt word), the dynamic step rate's dt; then the boot's phases and the UI thread's
//! adoption.
//! Each write is ONE compare-and-swap: a word that is not what the gate expects (a foreign owner) is never
//! overwritten, the pathing release's 16 bytes included (one 16-byte compare-and-swap).
use x4::data::thread_state;
use x4::{CText, image, os, patch, tls};

use super::c_api;
use super::pins_check::hash_ok;
use super::types::{
    DT_BRANCH_GAME, DT_BRANCH_NOP, DT_BRANCH_RVA, DT_GUARD_RVA, DT_PIN_LENGTH, DT_PIN_RVA, DT_PIN_SHA,
    DT_WORD_RVA, PATH_WORD_RVA, WORD_RVA,
};

/// The DLL of the old fixed-tick mod, whose own dt patch ours must not race (C's L"x4lan_fixedtick_64.dll").
const FIXED_TICK_DLL: [u16; 23] = wide(b"x4lan_fixedtick_64.dll\0");
/// The boot's phases (C's boot_phase): waiting for the load, loading, loaded.
const PHASE_WAITING: i32 = 1;
/// The load runs.
const PHASE_LOADING: i32 = 2;
/// The load is done: the MoveWorker may be adopted as the UI thread.
const PHASE_LOADED: i32 = 3;
/// The view selector of X4's MoveWorker in its thread block.
const VIEW_MOVEWORKER: u8 = 1;

/// An ASCII text as a UTF-16 one (the terminating 0 included in `text`).
const fn wide<const N: usize>(text: &[u8; N]) -> [u16; N] {
    let mut out = [0u16; N];
    let mut i = 0;
    while i < N {
        out[i] = text[i] as u16;
        i += 1;
    }
    out
}

/// C's swap_word: the frame call's 8-byte word, `value` for `expected` (protection raised, one interlocked
/// swap, protection back, the word's instruction cache flushed); whether it held `expected`.
pub fn swap_word(expected: u64, value: u64) -> bool {
    patch::swap_code::<u64>(image::address(WORD_RVA), expected, value)
}

/// C's swap_path: the pathing release's 16-byte word, `value` for `expected` in ONE 16-byte compare-and-swap
/// (protection raised, the swap, protection back, the block's cache flushed); whether it held `expected`.
pub fn swap_path(expected: u128, value: u128) -> bool {
    patch::swap_block(c_api::image.get(), PATH_WORD_RVA, &expected.to_le_bytes(), &value.to_le_bytes())
}

/// C's swap_dt_branch: FrameTick's 2-byte movie-capture branch, `value` for `expected`, as swap_word.
pub fn swap_dt_branch(expected: u16, value: u16) -> bool {
    patch::swap_code::<u16>(image::address(DT_BRANCH_RVA), expected, value)
}

/// C's restore_dt: while the fixed dt is installed, the game's branch and dt word back, each only where it is
/// still ours; dt_restored when both were, and then no longer installed.
pub fn restore_dt() {
    if c_api::dt_installed.get() == 0 {
        return;
    }
    let branch = swap_dt_branch(DT_BRANCH_NOP, DT_BRANCH_GAME);
    let fixed = c_api::fixed_dt_bits.get();
    let actual = image::address(DT_WORD_RVA).compare_exchange_u64(fixed, c_api::saved_dt_bits.get());
    let restored = branch && actual == fixed;
    c_api::dt_restored.set(i32::from(restored));
    if restored {
        c_api::dt_installed.set(0);
    }
}

/// C's install_dt: refused with the old fixed-tick mod, X4's guard byte set or another dt code; else the
/// session's dt in place of the game's finite one, then the branch a nop (else the word put back).
pub fn install_dt() -> bool {
    if os::module_loaded(&FIXED_TICK_DLL)
        || image::address(DT_GUARD_RVA).load_plain::<u8>() != 0
        || !hash_ok(image::address(DT_PIN_RVA), DT_PIN_LENGTH, CText::of(DT_PIN_SHA))
    {
        return false;
    }
    let word = image::address(DT_WORD_RVA);
    let fixed = c_api::tick_dt().to_bits();
    c_api::fixed_dt_bits.set(fixed);
    let saved = word.load_plain::<u64>();
    c_api::saved_dt_bits.set(saved);
    if !word.load_plain::<f64>().is_finite() || word.compare_exchange_u64(saved, fixed) != saved {
        return false;
    }
    if !swap_dt_branch(DT_BRANCH_GAME, DT_BRANCH_NOP) {
        let _ = word.compare_exchange_u64(fixed, saved);
        return false;
    }
    c_api::dt_installed.set(1);
    true
}

/// C's trate_dt_write (the dynamic step rate, core/tick_rate.h): the dt word from the current 1/old to 1/hz,
/// only while the fixed dt is installed, `hz` is a valid rate and the word is still ours.
pub fn trate_dt_write(hz: u32) -> bool {
    if c_api::dt_installed.get() == 0 || c_api::tick_hz_valid(hz) == 0 {
        return false;
    }
    let bits = (1.0 / f64::from(hz)).to_bits();
    let fixed = c_api::fixed_dt_bits.get();
    if image::address(DT_WORD_RVA).compare_exchange_u64(fixed, bits) != fixed {
        return false;
    }
    c_api::fixed_dt_bits.set(bits);
    true
}

/// C's boot_next: waiting -> loading when X4 loads; loading -> loaded when it no longer does; else unchanged.
pub fn boot_next(phase: i32, loading: bool) -> i32 {
    match phase {
        PHASE_WAITING if loading => PHASE_LOADING,
        PHASE_LOADING if !loading => PHASE_LOADED,
        _ => phase,
    }
}

/// C's accept_ui: the calling thread is the UI thread. In the boot, once loaded and a step issued, the first
/// other thread than the main one whose X4 thread block has the MoveWorker's view selector becomes it.
pub fn accept_ui() -> bool {
    let thread = os::thread_id();
    if thread == c_api::ui_thread.get() {
        return true;
    }
    let boot_open = c_api::boot_mode.get() != 0
        && c_api::boot_phase.get() == PHASE_LOADED
        && c_api::boot_adopted.get() == 0
        && c_api::issued() != 0
        && thread != c_api::main_thread.get();
    if boot_open && tls::block_load::<u8>(thread_state::VIEW_SELECTOR) == Some(VIEW_MOVEWORKER) {
        c_api::ui_thread.set(thread);
        c_api::boot_adopted.set(1);
        return true;
    }
    false
}
