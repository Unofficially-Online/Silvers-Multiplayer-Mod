//! Changing X4's code: compare-and-swap of aligned 16-byte blocks, pages near the image that rewritten instructions
//! reach by rel32, and jump stubs on them.
use core::arch::asm;
use core::ffi::c_void;

use crate::image;
use crate::os::{self, FlushInstructionCache, GetCurrentProcess, VirtualAlloc, VirtualFree, VirtualProtect};

/// 16-byte compare-and-swap (lock cmpxchg16b); returns the value found.
///
/// # Safety
/// `at` is 16-aligned, writable, and 16 bytes long.
unsafe fn cas16(at: *mut u8, current: u128, desired: u128) -> u128 {
    let (found_lo, found_hi): (u64, u64);
    // rbx is reserved by LLVM as an operand, but the `reg` class may still hand it out: every register here is
    // named, the address in rsi and the desired low half in r11, swapped into rbx and back around the CAS (found by
    // the unoptimised build: `in(reg)` got rbx, and the swap lost the address).
    // SAFETY: the caller's contract; rbx is restored before the block ends.
    unsafe {
        asm!(
            "xchg r11, rbx",
            "lock cmpxchg16b xmmword ptr [rsi]",
            "mov rbx, r11",
            in("rsi") at,
            inout("r11") desired as u64 => _,
            inout("rax") current as u64 => found_lo,
            inout("rdx") (current >> 64) as u64 => found_hi,
            in("rcx") (desired >> 64) as u64,
            options(nostack),
        );
    }
    (u128::from(found_hi) << 64) | u128::from(found_lo)
}

fn protect(at: *mut u8, size: usize, protection: u32) -> Option<u32> {
    let mut old = 0u32;
    // SAFETY: VirtualProtect checks the range; failure is reported, not faulted.
    let ok = unsafe { VirtualProtect(at.cast(), size, protection, &mut old) != 0 };
    ok.then_some(old)
}

fn restore_protection(at: *mut u8, size: usize, old: u32) {
    let mut ignored = 0u32;
    // SAFETY: as protect; the instruction cache is flushed for the bytes that may have changed.
    unsafe {
        VirtualProtect(at.cast(), size, old, &mut ignored);
        FlushInstructionCache(GetCurrentProcess(), at.cast_const().cast(), size);
    }
}

/// Write `value` over `expected` at a 9.00 RVA: CAS of each aligned 16-byte block the bytes touch; every touched byte
/// must hold `expected` first. Blocks already rewritten are put back when a later block fails. Bytes across two
/// blocks are no single write (another thread can run the code between the two CASes); a span inside one page is
/// made writable once, so the blocks at least follow back to back. Returns true when every block was swapped.
/// (view_points view_cas_bytes; the C gate's other modules call this through the same name.)
pub fn cas_bytes(rva: u32, expected: &[u8], value: &[u8]) -> bool {
    let n = expected.len() as u32;
    debug_assert!(value.len() == expected.len() && n > 0);
    let first = rva & !15;
    let last = (rva + n - 1) & !15;
    let mut done = 0u32;
    let mut span_old = 0u32;
    let span = last != first
        && (image::p(first) as usize >> 12) == (image::p(last) as usize >> 12)
        && match protect(image::p(first), (last + 16 - first) as usize, os::PAGE_EXECUTE_READWRITE) {
            Some(old) => {
                span_old = old;
                true
            }
            None => false,
        };
    let mut block = first;
    while block <= last {
        let at = image::p(block);
        let mut old = os::PAGE_EXECUTE_READWRITE;
        let mut ok = span
            || match protect(at, 16, os::PAGE_EXECUTE_READWRITE) {
                Some(o) => {
                    old = o;
                    true
                }
                None => false,
            };
        if ok {
            // SAFETY: the block is 16-aligned code of the image (or its stand-in), now writable.
            let current = unsafe { at.cast::<u128>().read_unaligned() };
            let mut desired_bytes = current.to_le_bytes();
            let current_bytes = current.to_le_bytes();
            for i in 0..16u32 {
                let byte_at = block + i;
                if byte_at < rva || byte_at >= rva + n {
                    continue;
                }
                if current_bytes[i as usize] != expected[(byte_at - rva) as usize] {
                    ok = false;
                }
                desired_bytes[i as usize] = value[(byte_at - rva) as usize];
            }
            if ok {
                let desired = u128::from_le_bytes(desired_bytes);
                // SAFETY: as above.
                ok = unsafe { cas16(at, current, desired) } == current;
            }
            if !span {
                restore_protection(at, 16, old);
            }
        }
        if !ok {
            let mut back = first;
            while back < block {
                let q = image::p(back);
                if let Some(o2) = protect(q, 16, os::PAGE_EXECUTE_READWRITE) {
                    // SAFETY: as above, for an earlier block of this write.
                    let c2 = unsafe { q.cast::<u128>().read_unaligned() };
                    let mut d2 = c2.to_le_bytes();
                    for i in 0..16u32 {
                        let byte_at = back + i;
                        if byte_at >= rva && byte_at < rva + n {
                            d2[i as usize] = expected[(byte_at - rva) as usize];
                        }
                    }
                    // SAFETY: as above.
                    unsafe { cas16(q, c2, u128::from_le_bytes(d2)) };
                    restore_protection(q, 16, o2);
                }
                back += 16;
            }
            if span {
                restore_protection(image::p(first), (last + 16 - first) as usize, span_old);
            }
            return false;
        }
        done += 1;
        block += 16;
    }
    if span {
        restore_protection(image::p(first), (last + 16 - first) as usize, span_old);
    }
    done == (last - first) / 16 + 1
}

/// The rel32 an instruction of `length` bytes at a 9.00 RVA needs to reach `target`.
#[inline]
pub fn disp_to(rva: u32, length: u32, target: *const u8) -> i32 {
    (target as isize).wrapping_sub(image::p(rva).wrapping_add(length as usize) as isize) as i32
}

/// The target is within a rel32 of that instruction.
#[inline]
pub fn disp_fits(rva: u32, length: u32, target: *const u8) -> bool {
    let d =
        (target as isize as i64).wrapping_sub(image::p(rva).wrapping_add(length as usize) as isize as i64);
    d >= i64::from(i32::MIN) && d <= i64::from(i32::MAX)
}

/// A page of our own near the image (read-write), found by probing outward from `anchor` in 64 KiB steps up to
/// 0x70000000 away, nearer first, below before above; `accept` decides (and may fill it); a refused page is
/// released and the search goes on. Null when none.
pub fn alloc_near(anchor: *const u8, size: usize, mut accept: impl FnMut(*mut u8) -> bool) -> *mut u8 {
    let at = (anchor as usize) & !65535usize;
    let mut distance = 65536usize;
    while distance < 0x7000_0000 {
        for sign in [-1isize, 1] {
            let candidate = if sign < 0 { at.wrapping_sub(distance) } else { at.wrapping_add(distance) };
            // SAFETY: VirtualAlloc at a hint either maps fresh memory or fails.
            let p = unsafe {
                VirtualAlloc(
                    candidate as *mut c_void,
                    size,
                    os::MEM_RESERVE | os::MEM_COMMIT,
                    os::PAGE_READWRITE,
                )
            }
            .cast::<u8>();
            if p.is_null() {
                continue;
            }
            if accept(p) {
                return p;
            }
            // SAFETY: p is the allocation just made.
            unsafe { VirtualFree(p.cast(), 0, os::MEM_RELEASE) };
        }
        distance += 65536;
    }
    core::ptr::null_mut()
}

/// Fill a fresh page with `jmp [rip+0]; dq target` and make it executable (read-only); false when the protection
/// change fails. `page` is a page `alloc_near` just returned (not yet shared with anything), `size` its size.
pub fn make_jump_stub(page: *mut u8, size: usize, target: *const c_void) -> bool {
    const JUMP: [u8; 6] = [0xff, 0x25, 0, 0, 0, 0];
    // SAFETY: page is our fresh read-write allocation of `size` >= 14 bytes.
    unsafe {
        core::ptr::copy_nonoverlapping(JUMP.as_ptr(), page, 6);
        page.add(6).cast::<*const c_void>().write_unaligned(target);
    }
    if protect(page, size, os::PAGE_EXECUTE_READ).is_none() {
        return false;
    }
    // SAFETY: flushing our own page.
    unsafe { FlushInstructionCache(GetCurrentProcess(), page.cast_const().cast(), size) };
    true
}

/// The C unit's name for `cas_bytes` (determinism/attention/view_points/rust.h: `view_cas_bytes`, which many C modules call).
#[unsafe(no_mangle)]
pub extern "C" fn x4_patch_cas_bytes(
    rva: u32,
    expected: *const u8,
    value: *const u8,
    n: u32,
) -> core::ffi::c_int {
    let expected = crate::ffi::slice(expected, n as usize);
    let value = crate::ffi::slice(value, n as usize);
    if expected.is_empty() || value.len() != expected.len() {
        return 0;
    }
    cas_bytes(rva, expected, value) as core::ffi::c_int
}
