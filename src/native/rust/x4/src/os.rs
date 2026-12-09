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
    pub(crate) fn TryEnterCriticalSection(section: *mut c_void) -> i32;
    pub(crate) fn AddVectoredExceptionHandler(first: u32, handler: *const c_void) -> *mut c_void;
    pub(crate) fn QueryPerformanceCounter(count: *mut i64) -> i32;
    pub(crate) fn QueryPerformanceFrequency(frequency: *mut i64) -> i32;
    fn GetLastError() -> u32;
    pub(crate) fn RaiseException(code: u32, flags: u32, count: u32, arguments: *const usize);
    pub(crate) fn RtlCaptureContext(context: *mut c_void);
    pub(crate) fn RtlLookupFunctionEntry(pc: u64, image_base: *mut u64, history: *mut c_void) -> *mut c_void;
    pub(crate) fn RtlVirtualUnwind(
        handler_type: u32,
        image_base: u64,
        pc: u64,
        function: *mut c_void,
        context: *mut c_void,
        handler_data: *mut *mut c_void,
        establisher_frame: *mut u64,
        context_pointers: *mut c_void,
    ) -> *mut c_void;
    fn SetLastError(code: u32);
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

/// The function `name` a loaded DLL exports (C's `GetProcAddress(GetModuleHandleW(module), name)`; `module` UTF-16
/// with a terminating 0, refused otherwise); None when the DLL is not loaded or has no such export. X4's Lua runtime
/// (`lua::export`), kernel32's and ntdll's calls a module looks up before it arms. The answer becomes a typed
/// function by `Address::as_c_fn::<F>()`.
pub fn export(module: &[u16], name: &core::ffi::CStr) -> Option<crate::Address> {
    if module.last() != Some(&0) {
        return None;
    }
    // SAFETY: a NUL-terminated wide string that lives for the call.
    let handle = unsafe { GetModuleHandleW(module.as_ptr()) };
    if handle.is_null() {
        return None;
    }
    // SAFETY: a module handle Windows just gave and a NUL-terminated name.
    let function = unsafe { GetProcAddress(handle, name.as_ptr()) };
    (!function.is_null()).then(|| crate::Address::new(function as usize))
}

/// A DLL of that name is loaded (C's `GetModuleHandleA(name) != NULL`).
#[inline]
pub fn module_loaded_c(name: &core::ffi::CStr) -> bool {
    // SAFETY: a NUL-terminated string that lives for the call.
    unsafe { !GetModuleHandleA(name.as_ptr()).is_null() }
}

/// Release memory this crate allocated (or a test's VirtualAlloc'd stand-in).
#[inline]
pub fn release(address: *mut u8) -> bool {
    // SAFETY: VirtualFree checks its argument; a pointer not from VirtualAlloc fails and changes nothing.
    unsafe { VirtualFree(address.cast(), 0, MEM_RELEASE) != 0 }
}

/// QueryPerformanceCounter's count.
#[inline]
pub fn performance_counter() -> i64 {
    let mut count = 0i64;
    // SAFETY: an out-parameter on the stack.
    unsafe { QueryPerformanceCounter(&mut count) };
    count
}

/// QueryPerformanceFrequency's counts per second.
#[inline]
pub fn performance_frequency() -> i64 {
    let mut frequency = 0i64;
    // SAFETY: an out-parameter on the stack.
    unsafe { QueryPerformanceFrequency(&mut frequency) };
    frequency
}

/// GetLastError (a hook that calls Windows keeps X4's value: C saves and puts it back).
#[inline]
pub fn last_error() -> u32 {
    // SAFETY: no arguments.
    unsafe { GetLastError() }
}

/// SetLastError
#[inline]
pub fn set_last_error(code: u32) {
    // SAFETY: a value argument.
    unsafe { SetLastError(code) }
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

unsafe extern "system" {
    fn GetModuleHandleA(name: *const core::ffi::c_char) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const core::ffi::c_char) -> *mut c_void;
    fn GetAsyncKeyState(key: i32) -> i16;
    fn GetForegroundWindow() -> *mut c_void;
    fn GetWindowThreadProcessId(window: *mut c_void, process: *mut u32) -> u32;
    fn GetCurrentProcessId() -> u32;
    fn MapVirtualKeyW(code: u32, map: u32) -> u32;
}

/// The CPU's time-stamp counter (rdtsc).
#[inline(always)]
pub fn timestamp_counter() -> u64 {
    // SAFETY: rdtsc reads a counter; it has no memory effects.
    unsafe { core::arch::x86_64::_rdtsc() }
}

/// GetAsyncKeyState(key): the key's state bits.
#[inline]
pub fn async_key_state(key: i32) -> i16 {
    // SAFETY: a value argument.
    unsafe { GetAsyncKeyState(key) }
}

/// This process owns the foreground window (C's GetForegroundWindow + GetWindowThreadProcessId ==
/// GetCurrentProcessId; false without a foreground window).
pub fn foreground_window_is_ours() -> bool {
    // SAFETY: plain Windows calls; the process id is an out-parameter on the stack.
    unsafe {
        let window = GetForegroundWindow();
        let mut process = 0u32;
        !window.is_null()
            && GetWindowThreadProcessId(window, &mut process) != 0
            && process == GetCurrentProcessId()
    }
}

/// MapVirtualKeyW(code, map).
#[inline]
pub fn map_virtual_key(code: u32, map: u32) -> u32 {
    // SAFETY: value arguments.
    unsafe { MapVirtualKeyW(code, map) }
}
