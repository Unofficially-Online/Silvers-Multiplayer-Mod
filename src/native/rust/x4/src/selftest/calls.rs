//! Batch R2 part 2's calls, read back by test_x4_near.c (x4/tests/test_x4_near_calls.h): a hook entry that knows
//! X4's return address, a vtable entry swapped, a C call of 13 and 15 arguments, a DLL's export by name, a near
//! page anchored at an image stand-in.
use core::ffi::{CStr, c_char, c_int, c_void};

use crate::Address;
use crate::ffi;
use crate::patch::{self, CodePage};

/// The body behind `x4_test_return_entry`: X4's one argument, then the return address the entry loaded.
extern "C" fn return_body(x: u32, ret: Address) -> usize {
    ret.value() ^ x as usize
}
crate::return_address_hook!(x4_test_return_entry, return_body, 1);

/// The body behind `x4_test_return_entry3`: three arguments, then the return address.
extern "C" fn return_body3(a: u32, b: u32, c: u32, ret: Address) -> usize {
    ret.value() ^ (a as usize) ^ ((b as usize) << 8) ^ ((c as usize) << 16)
}
crate::return_address_hook!(x4_test_return_entry3, return_body3, 3);

/// patch::swap_entry (protect 1) or swap_entry_unprotected (protect 0): 1 when the entry held `expected`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_swap_entry(
    entry: *mut c_void,
    expected: *const c_void,
    value: *const c_void,
    protect: c_int,
) -> c_int {
    let (entry, expected, value) =
        (Address::new(entry as usize), Address::new(expected as usize), Address::new(value as usize));
    let swapped = if protect != 0 {
        patch::swap_entry(entry, expected, value)
    } else {
        patch::swap_entry_unprotected(entry, expected, value)
    };
    c_int::from(swapped)
}

/// X4's widest call kinds: 13 arguments (pilot_aim, md_media).
type Call13 = extern "C" fn(u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64) -> u64;
/// And 15 (local_audio's sound start).
type Call15 = extern "C" fn(u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64, u64) -> u64;

/// `function` called as a C function of 13 arguments (1..13) and, through `function15`, of 15 (1..15): the two
/// answers summed; u64::MAX when either is NULL.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_call_wide(function: *const c_void, function15: *const c_void) -> u64 {
    let (Some(f13), Some(f15)) = (
        Address::new(function as usize).as_c_fn::<Call13>(),
        Address::new(function15 as usize).as_c_fn::<Call15>(),
    ) else {
        return u64::MAX;
    };
    f13(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13) + f15(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15)
}

/// os::export(module (UTF-16, `length` units without the 0), name); with `lua` set, lua::export(name) instead.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_export(
    module: *const u16,
    length: usize,
    name: *const c_char,
    lua: c_int,
) -> *const c_void {
    if name.is_null() {
        return core::ptr::null();
    }
    // SAFETY: the test passes a NUL-terminated name.
    let name = unsafe { CStr::from_ptr(name) };
    let found = if lua != 0 {
        crate::lua::export(name)
    } else {
        let mut wide = [0u16; 64];
        let units = ffi::slice(module, length.min(63));
        wide[..units.len()].copy_from_slice(units);
        crate::os::export(&wide[..=units.len()], name)
    };
    found.map_or(core::ptr::null(), |address| address.value() as *const c_void)
}

/// CodePage::<4096>::near_in(base, rva900, span, ..): the first `refuse` candidates refused, every later one taken;
/// the page (NULL when none) and in `shown` how many candidates the search offered.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_near_in(
    base: *mut u8,
    rva900: u32,
    span: usize,
    refuse: u32,
    shown: *mut u32,
) -> *mut u8 {
    let mut count = 0u32;
    let found = CodePage::<4096>::near_in(Address::new(base as usize), rva900, span, |_| {
        count += 1;
        count > refuse
    });
    ffi::put(shown, count);
    found.map_or(core::ptr::null_mut(), CodePage::as_c)
}
