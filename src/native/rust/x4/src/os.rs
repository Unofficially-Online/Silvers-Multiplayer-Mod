//! The few Windows calls the gate's Rust makes, declared by hand (no crate, no import library of our own: the C
//! unit's link already brings kernel32's).
use core::ffi::c_void;

pub(crate) const MEM_COMMIT: u32 = 0x1000;
pub(crate) const MEM_RESERVE: u32 = 0x2000;
pub(crate) const MEM_RELEASE: u32 = 0x8000;
pub(crate) const PAGE_READWRITE: u32 = 0x04;
pub(crate) const PAGE_EXECUTE_READ: u32 = 0x20;
pub(crate) const PAGE_EXECUTE_READWRITE: u32 = 0x40;

unsafe extern "system" {
    fn GetCurrentThreadId() -> u32;
    fn GetModuleHandleW(name: *const u16) -> *mut c_void;
    pub(crate) fn VirtualAlloc(address: *mut c_void, size: usize, kind: u32, protect: u32) -> *mut c_void;
    pub(crate) fn VirtualFree(address: *mut c_void, size: usize, kind: u32) -> i32;
    pub(crate) fn VirtualProtect(address: *mut c_void, size: usize, protect: u32, old: *mut u32) -> i32;
    pub(crate) fn FlushInstructionCache(process: *mut c_void, address: *const c_void, size: usize) -> i32;
    pub(crate) fn GetCurrentProcess() -> *mut c_void;
    pub(crate) fn RtlCaptureStackBackTrace(
        skip: u32,
        count: u32,
        frames: *mut *mut c_void,
        hash: *mut u32,
    ) -> u16;
    pub(crate) fn InitializeCriticalSection(section: *mut c_void);
    pub(crate) fn EnterCriticalSection(section: *mut c_void);
    pub(crate) fn LeaveCriticalSection(section: *mut c_void);
    pub(crate) fn AddVectoredExceptionHandler(first: u32, handler: *const c_void) -> *mut c_void;
    pub(crate) fn QueryPerformanceCounter(count: *mut i64) -> i32;
    pub(crate) fn QueryPerformanceFrequency(frequency: *mut i64) -> i32;
}

/// This thread's id.
#[inline]
pub fn thread_id() -> u32 {
    // SAFETY: no arguments, no failure.
    unsafe { GetCurrentThreadId() }
}

/// A DLL of that name is loaded (`name` UTF-16 with a terminating 0).
#[inline]
pub fn module_loaded(name: &[u16]) -> bool {
    debug_assert!(name.last() == Some(&0));
    // SAFETY: a NUL-terminated wide string that lives for the call.
    unsafe { !GetModuleHandleW(name.as_ptr()).is_null() }
}

/// Release memory this crate allocated (or a test's VirtualAlloc'd stand-in).
#[inline]
pub fn release(address: *mut u8) -> bool {
    // SAFETY: VirtualFree checks its argument; a pointer not from VirtualAlloc fails and changes nothing.
    unsafe { VirtualFree(address.cast(), 0, MEM_RELEASE) != 0 }
}

/// A performance-counter reading in nanoseconds (benchmarks).
pub fn now_ns() -> u64 {
    let (mut count, mut frequency) = (0i64, 0i64);
    // SAFETY: out-parameters on the stack.
    unsafe {
        QueryPerformanceCounter(&mut count);
        QueryPerformanceFrequency(&mut frequency);
    }
    ((count as i128 * 1_000_000_000) / frequency.max(1) as i128) as u64
}

/// The return addresses of this thread's stack by RtlCaptureStackBackTrace (stops at the gate's stub pages).
#[inline]
pub fn capture_rtl(skip: u32, frames: &mut [*mut c_void]) -> usize {
    // SAFETY: frames is a live buffer of frames.len() pointers.
    unsafe {
        RtlCaptureStackBackTrace(skip, frames.len() as u32, frames.as_mut_ptr(), core::ptr::null_mut())
            as usize
    }
}
