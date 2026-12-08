//! A guarded copy without SEH: what replaces C's `__try { memcpy } __except` in pure Rust.
//!
//! The copy is one `rep movsb` in a naked function whose fault point and recovery point are fixed labels. A
//! vectored exception handler, registered once and LAST (so every other handler sees the fault first, exactly as
//! they see a fault inside C's __try), recognises an access violation or guard-page fault whose RIP is that one
//! instruction, moves RIP to the recovery label and continues: the copy returns 0. Nothing unwinds, no thread
//! state is kept: the faulting instruction's address alone says the fault is ours. Any other fault is not ours.
//!
//! The gate's modules read X4 memory through `mem::read` (the C gate's read_local: it also counts, honours the
//! fast-read switch and shows patched code as X4's bytes). This copy is the primitive a Rust-only reader would use
//! instead of `__try`; its cost per read and per fault is measured by the gate tests (test_x4_rust.c).
use core::arch::naked_asm;
use core::ffi::c_void;
use core::sync::atomic::{AtomicU8, Ordering};

use crate::os::AddVectoredExceptionHandler;

const EXCEPTION_ACCESS_VIOLATION: u32 = 0xc000_0005;
const EXCEPTION_GUARD_PAGE: u32 = 0x8000_0001;
const EXCEPTION_CONTINUE_EXECUTION: i32 = -1;
const EXCEPTION_CONTINUE_SEARCH: i32 = 0;
/// CONTEXT.Rip (x64).
const CONTEXT_RIP: usize = 0xf8;

/// Copy `n` bytes from `source` to `dest`; 1, or 0 when a byte of `source` faulted (dest then partly written).
///
/// # Safety
/// `dest` must be writable for `n` bytes (our own buffer). `source` may be anything.
#[unsafe(naked)]
pub unsafe extern "C" fn copy_raw(dest: *mut u8, source: *const u8, n: usize) -> u32 {
    // rdi and rsi are callee-saved in the Windows x64 ABI: kept in r9/r10 (volatile) around the copy.
    naked_asm!(
        "mov r9, rdi",
        "mov r10, rsi",
        "mov rdi, rcx",
        "mov rsi, rdx",
        "mov rcx, r8",
        ".globl x4_guard_fault_point",
        "x4_guard_fault_point:",
        "rep movsb",
        "mov rdi, r9",
        "mov rsi, r10",
        "mov eax, 1",
        "ret",
        ".globl x4_guard_recovery_point",
        "x4_guard_recovery_point:",
        "mov rdi, r9",
        "mov rsi, r10",
        "xor eax, eax",
        "ret",
    )
}

unsafe extern "C" {
    static x4_guard_fault_point: u8;
    static x4_guard_recovery_point: u8;
}

#[repr(C)]
struct ExceptionPointers {
    record: *const u32,
    context: *mut u8,
}

extern "system" fn handler(info: *mut ExceptionPointers) -> i32 {
    // SAFETY: Windows passes valid EXCEPTION_POINTERS; the code is the record's first field, RIP is at 0xf8.
    unsafe {
        let code = *(*info).record;
        if code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_GUARD_PAGE {
            return EXCEPTION_CONTINUE_SEARCH;
        }
        let rip = (*info).context.add(CONTEXT_RIP).cast::<u64>();
        if *rip != (&raw const x4_guard_fault_point) as u64 {
            return EXCEPTION_CONTINUE_SEARCH;
        }
        *rip = (&raw const x4_guard_recovery_point) as u64;
    }
    EXCEPTION_CONTINUE_EXECUTION
}

static INSTALLED: AtomicU8 = AtomicU8::new(0);

fn install() -> bool {
    if INSTALLED.load(Ordering::Acquire) == 2 {
        return true;
    }
    if INSTALLED.compare_exchange(0, 1, Ordering::AcqRel, Ordering::Acquire).is_ok() {
        // SAFETY: registering a handler function that lives for the process (this DLL is never unloaded while armed).
        let added = unsafe { AddVectoredExceptionHandler(0, handler as *const c_void) };
        INSTALLED.store(if added.is_null() { 0 } else { 2 }, Ordering::Release);
        return !added.is_null();
    }
    while INSTALLED.load(Ordering::Acquire) == 1 {
        core::hint::spin_loop();
    }
    INSTALLED.load(Ordering::Acquire) == 2
}

/// The bytes at `source` into `dest`; false when any byte of the source was unreadable (null source: false).
#[inline]
pub fn copy(dest: &mut [u8], source: *const u8) -> bool {
    if source.is_null() || !install() {
        return false;
    }
    // SAFETY: dest is a live mutable slice; the source is guarded by the handler above.
    unsafe { copy_raw(dest.as_mut_ptr(), source, dest.len()) != 0 }
}

/// The gate test's entry: the guarded copy (1 copied, 0 a byte faulted).
#[unsafe(no_mangle)]
pub extern "C" fn x4_guard_copy(dest: *mut u8, source: *const u8, n: usize) -> core::ffi::c_int {
    copy(crate::ffi::slice_mut(dest, n), source) as core::ffi::c_int
}

/// The gate test's benchmark: `count` guarded 8-byte reads of `source` (Rust copy); the sum read.
#[unsafe(no_mangle)]
pub extern "C" fn x4_guard_bench(source: *const u8, count: u64) -> u64 {
    let mut sum = 0u64;
    for _ in 0..count {
        let mut word = [0u8; 8];
        if copy(&mut word, core::hint::black_box(source)) {
            sum = sum.wrapping_add(u64::from_le_bytes(word));
        }
    }
    sum
}

/// The gate test's benchmark: `count` 8-byte reads of `source` through the gate's read (mem::read, the bridge).
#[unsafe(no_mangle)]
pub extern "C" fn x4_mem_bench(source: *const u8, count: u64) -> u64 {
    let mut sum = 0u64;
    for _ in 0..count {
        if let Some(word) = crate::mem::read::<u64>(core::hint::black_box(source)) {
            sum = sum.wrapping_add(word);
        }
    }
    sum
}
