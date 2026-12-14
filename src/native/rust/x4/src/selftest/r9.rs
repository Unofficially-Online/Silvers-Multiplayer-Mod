//! Batch R9, read back by test_x4_near.c (x4/tests/test_x4_near_regions.h test_xr_r9) against C's own answers:
//! return-address entries of five to eight arguments (nav_search's search: four registers, then a float, a
//! pointer, a byte and a double on the stack), their frame unwound through.
use core::ffi::{c_int, c_void};
use core::sync::atomic::{AtomicU32, AtomicU64, Ordering};

use crate::Address;

/// 1 when the last `return_body8` found its own return address in a stack walk from inside it, else 0.
static WALKED8: AtomicU32 = AtomicU32::new(0);

/// The register arguments and the return address mixed as the C reference mixes them.
fn mix(a: u64, b: u64, c: u64, d: u64, ret: Address) -> u64 {
    ret.value() as u64 ^ a ^ (b << 4) ^ (c << 8) ^ (d << 12)
}

/// Five arguments: the fifth a float on the stack.
extern "C" fn return_body5(a: u64, b: u64, c: u64, d: u64, e: f32, ret: Address) -> u64 {
    mix(a, b, c, d, ret) ^ (u64::from(e.to_bits()) << 16)
}
crate::return_address_hook!(x4_test_return_entry5, return_body5, 5);

/// Six arguments: then a pointer-sized word.
extern "C" fn return_body6(a: u64, b: u64, c: u64, d: u64, e: f32, f: u64, ret: Address) -> u64 {
    return_body5(a, b, c, d, e, ret) ^ (f << 20)
}
crate::return_address_hook!(x4_test_return_entry6, return_body6, 6);

/// Seven arguments: then a byte.
#[allow(clippy::too_many_arguments)]
extern "C" fn return_body7(a: u64, b: u64, c: u64, d: u64, e: f32, f: u64, g: u8, ret: Address) -> u64 {
    return_body6(a, b, c, d, e, f, ret) ^ (u64::from(g) << 24)
}
crate::return_address_hook!(x4_test_return_entry7, return_body7, 7);

/// Eight arguments (nav_search's shape): then a double; walks the stack from inside.
#[allow(clippy::too_many_arguments)]
extern "C" fn return_body8(
    a: u64,
    b: u64,
    c: u64,
    d: u64,
    e: f32,
    f: u64,
    g: u8,
    h: f64,
    ret: Address,
) -> u64 {
    let mut frames = [core::ptr::null_mut::<c_void>(); 8];
    let found = crate::os::capture_rtl(0, &mut frames);
    let walked = frames[..found].iter().any(|&frame| frame as usize == ret.value());
    WALKED8.store(u32::from(walked), Ordering::Relaxed);
    return_body7(a, b, c, d, e, f, g, ret) ^ h.to_bits().rotate_left(28)
}
crate::return_address_hook!(x4_test_return_entry8, return_body8, 8);

/// 1 when the last `return_body10` found its own return address in a stack walk from inside it, else 0.
static WALKED10: AtomicU32 = AtomicU32::new(0);

/// Nine arguments (InitializeShip's count): then a word.
#[allow(clippy::too_many_arguments)]
extern "C" fn return_body9(
    a: u64,
    b: u64,
    c: u64,
    d: u64,
    e: f32,
    f: u64,
    g: u8,
    h: f64,
    i: u64,
    ret: Address,
) -> u64 {
    return_body7(a, b, c, d, e, f, g, ret) ^ h.to_bits().rotate_left(28) ^ i.rotate_left(36)
}
crate::return_address_hook!(x4_test_return_entry9, return_body9, 9);

/// Ten arguments (Generate's count): then a 32-bit word; walks the stack from inside.
#[allow(clippy::too_many_arguments)]
extern "C" fn return_body10(
    a: u64,
    b: u64,
    c: u64,
    d: u64,
    e: f32,
    f: u64,
    g: u8,
    h: f64,
    i: u64,
    j: u32,
    ret: Address,
) -> u64 {
    let mut frames = [core::ptr::null_mut::<c_void>(); 8];
    let found = crate::os::capture_rtl(0, &mut frames);
    let walked = frames[..found].iter().any(|&frame| frame as usize == ret.value());
    WALKED10.store(u32::from(walked), Ordering::Relaxed);
    return_body9(a, b, c, d, e, f, g, h, i, ret) ^ (u64::from(j) << 40)
}
crate::return_address_hook!(x4_test_return_entry10, return_body10, 10);

/// Whether the last ten-argument body's stack walk passed through the entry's frame to its caller.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_return_walked10() -> c_int {
    WALKED10.load(Ordering::Relaxed) as c_int
}

/// Whether the last eight-argument body's stack walk passed through the entry's frame to its caller.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_return_walked8() -> c_int {
    WALKED8.load(Ordering::Relaxed) as c_int
}

// ---- Batch R21: register_note! (warp_rng's wr_construct), read back by test_xr_r21 ----

/// The words `x4_test_noted_entry` notes rdi and r12 into: a word before them, so the field's offset counts.
#[repr(C)]
pub struct NoteState {
    /// Untouched by the note (the test checks it stays 0).
    before: AtomicU64,
    /// rdi, then r12, at the last call.
    regs: [AtomicU64; 2],
}

/// The note's state (a module's state static in a real use).
static NOTE_STATE: NoteState =
    NoteState { before: AtomicU64::new(0), regs: [AtomicU64::new(0), AtomicU64::new(0)] };

crate::register_note!(x4_test_noted_entry, NOTE_STATE, NoteState, regs, [rdi => 0, r12 => 1],
    super::calls::x4_test_return_entry);

/// The three words of the note's state (before, rdi, r12) into `out`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_noted_words(out: *mut u64) {
    let words = [&NOTE_STATE.before, &NOTE_STATE.regs[0], &NOTE_STATE.regs[1]];
    for (i, word) in words.iter().enumerate() {
        crate::ffi::put(out.wrapping_add(i), word.load(Ordering::Relaxed));
    }
}
