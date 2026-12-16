//! Threads, events and semaphores as the C modules use them: the same Windows calls (CreateThread,
//! WaitForSingleObject, CloseHandle, SuspendThread, ResumeThread, SetThreadPriority, CreateEventW, SetEvent,
//! ResetEvent, CreateSemaphoreW, ReleaseSemaphore, Sleep) with C's arguments, in the order the module makes them.
//! A handle is kept in state as C keeps its HANDLE (`Cell<Option<Handle>>`, None = NULL).
use core::ffi::c_void;
use core::ptr::NonNull;

use crate::Address;

mod context;
mod find;
mod scoped;

pub use context::{CONTROL, Context, FLOATING_POINT, INTEGER};
pub use find::{Found, sample, tls_slot_by_name, yield_now};
pub use scoped::{SCOPED_HELPERS_MAX, scoped};

/// A thread's entry, C's `DWORD WINAPI entry(LPVOID argument)`.
pub type Entry = extern "system" fn(Address) -> u32;

/// CreateThread's flag: the stack size is a reservation (STACK_SIZE_PARAM_IS_A_RESERVATION).
pub const STACK_RESERVATION: u32 = 0x0001_0000;
/// CreateThread's flag: the thread starts suspended (CREATE_SUSPENDED).
pub const START_SUSPENDED: u32 = 0x0000_0004;
/// A wait without a time limit (INFINITE).
pub const WAIT_FOREVER: u32 = u32::MAX;
/// A wait's answer when the object was signalled (WAIT_OBJECT_0).
pub const WAIT_SIGNALLED: u32 = 0;
/// A wait's answer when the time ran out (WAIT_TIMEOUT).
pub const WAIT_TIMED_OUT: u32 = 0x102;

#[cfg(windows)]
unsafe extern "system" {
    fn CreateThread(
        attributes: *mut c_void,
        stack: usize,
        entry: Entry,
        argument: Address,
        flags: u32,
        id: *mut u32,
    ) -> *mut c_void;
    fn WaitForSingleObject(handle: *mut c_void, milliseconds: u32) -> u32;
    fn CloseHandle(handle: *mut c_void) -> i32;
    fn SuspendThread(handle: *mut c_void) -> u32;
    fn ResumeThread(handle: *mut c_void) -> u32;
    fn SetThreadPriority(handle: *mut c_void, priority: i32) -> i32;
    fn CreateEventW(
        attributes: *mut c_void,
        manual_reset: i32,
        initial: i32,
        name: *const u16,
    ) -> *mut c_void;
    fn SetEvent(handle: *mut c_void) -> i32;
    fn ResetEvent(handle: *mut c_void) -> i32;
    fn CreateSemaphoreW(attributes: *mut c_void, initial: i32, maximum: i32, name: *const u16)
    -> *mut c_void;
    fn ReleaseSemaphore(handle: *mut c_void, count: i32, previous: *mut i32) -> i32;
    fn Sleep(milliseconds: u32);
    fn OpenThread(access: u32, inherit: i32, id: u32) -> *mut c_void;
    fn GetThreadTimes(
        thread: *mut c_void,
        created: *mut u64,
        exited: *mut u64,
        kernel: *mut u64,
        user: *mut u64,
    ) -> i32;
    fn WaitForMultipleObjects(count: u32, handles: *const Handle, all: i32, milliseconds: u32) -> u32;
    fn GetCurrentThread() -> *mut c_void;
    fn CreateWaitableTimerExW(
        attributes: *mut c_void,
        name: *const u16,
        flags: u32,
        access: u32,
    ) -> *mut c_void;
    fn SetWaitableTimer(
        timer: *mut c_void,
        due: *const i64,
        period: i32,
        completion: *mut c_void,
        argument: *mut c_void,
        resume: i32,
    ) -> i32;
    fn SwitchToThread() -> i32;
    fn SetThreadIdealProcessor(thread: *mut c_void, number: u32) -> u32;
}
#[cfg(not(windows))]
use crate::platform::win32::{
    CloseHandle, CreateEventW, CreateSemaphoreW, CreateThread, CreateWaitableTimerExW, GetCurrentThread,
    GetThreadTimes, OpenThread, ReleaseSemaphore, ResetEvent, ResumeThread, SetEvent,
    SetThreadIdealProcessor, SetThreadPriority, SetWaitableTimer, Sleep, SuspendThread, SwitchToThread,
    WaitForMultipleObjects, WaitForSingleObject,
};

/// OpenThread's right to suspend and resume (THREAD_SUSPEND_RESUME).
pub const OPEN_SUSPEND_RESUME: u32 = 0x0002;
/// OpenThread's right to read the registers (THREAD_GET_CONTEXT).
pub const OPEN_GET_CONTEXT: u32 = 0x0008;
/// OpenThread's right to query (THREAD_QUERY_INFORMATION).
pub const OPEN_QUERY: u32 = 0x0040;
/// OpenThread's right to the limited queries (THREAD_QUERY_LIMITED_INFORMATION).
pub const OPEN_QUERY_LIMITED: u32 = 0x0800;
/// OpenThread's right to set information (THREAD_SET_INFORMATION: the ideal processor).
pub const OPEN_SET_INFORMATION: u32 = 0x0020;
/// OpenThread's right to the limited settings (THREAD_SET_LIMITED_INFORMATION: the selected CPU sets).
pub const OPEN_SET_LIMITED: u32 = 0x0400;

/// C's `OpenThread(access, FALSE, id)`: the thread's handle, None when it failed. Close it with `close`.
pub fn open(id: u32, access: u32) -> Option<Handle> {
    // SAFETY: a plain Windows call with value arguments.
    handle_of(unsafe { OpenThread(access, 0, id) })
}

/// A wait's answer when it failed (WAIT_FAILED).
pub const WAIT_FAILED: u32 = u32::MAX;

/// C's `WaitForMultipleObjects(n, handles, FALSE, milliseconds)`: WAIT_SIGNALLED + i for the first signalled
/// handle i, WAIT_TIMED_OUT, or Windows' other answers (WAIT_FAILED for an empty list or more than 64 handles,
/// as Windows refuses them).
pub fn wait_any(handles: &[Handle], milliseconds: u32) -> u32 {
    let Ok(count) = u32::try_from(handles.len()) else {
        return WAIT_FAILED;
    };
    // SAFETY: Handle is a transparent HANDLE; Windows reads `count` of them and checks the count itself.
    unsafe { WaitForMultipleObjects(count, handles.as_ptr(), 0, milliseconds) }
}

/// A Windows handle (a thread, an event, a semaphore) as C holds its HANDLE; `Option<Handle>` is C's HANDLE with
/// None for NULL.
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Handle(NonNull<c_void>);

// SAFETY: a Handle is a transparent non-null pointer, so Option<Handle> is C's HANDLE with None as NULL.
unsafe impl crate::c::SameLayout<*mut c_void> for Option<Handle> {}

/// The handle of a Windows call's answer; None for NULL (the call failed).
fn handle_of(raw: *mut c_void) -> Option<Handle> {
    NonNull::new(raw).map(Handle)
}

/// C's `CreateThread(NULL, stack, entry, argument, flags, NULL)`: the new thread's handle, None when it failed.
pub fn start(stack: usize, entry: Entry, argument: Address, flags: u32) -> Option<Handle> {
    // SAFETY: a plain Windows call with C's arguments; the entry has the start routine's ABI.
    handle_of(unsafe {
        CreateThread(core::ptr::null_mut(), stack, entry, argument, flags, core::ptr::null_mut())
    })
}

/// C's `CreateEventW(NULL, manual_reset, initially_set, NULL)`: an unnamed event, None when it failed.
pub fn event_create(manual_reset: bool, initially_set: bool) -> Option<Handle> {
    // SAFETY: a plain Windows call.
    handle_of(unsafe {
        CreateEventW(
            core::ptr::null_mut(),
            i32::from(manual_reset),
            i32::from(initially_set),
            core::ptr::null(),
        )
    })
}

/// C's `CreateSemaphoreW(NULL, initial, maximum, NULL)`: an unnamed semaphore, None when it failed.
pub fn semaphore_create(initial: i32, maximum: i32) -> Option<Handle> {
    // SAFETY: a plain Windows call.
    handle_of(unsafe { CreateSemaphoreW(core::ptr::null_mut(), initial, maximum, core::ptr::null()) })
}

/// SetThreadPriority's lowest priority (THREAD_PRIORITY_LOWEST).
pub const PRIORITY_LOWEST: i32 = -2;

/// C's `GetCurrentThread()`: the calling thread's pseudo-handle (for set_priority and the like; never close it).
pub fn current() -> Handle {
    // SAFETY: a plain Windows call; the pseudo-handle is a constant, never NULL.
    let raw = unsafe { GetCurrentThread() };
    Handle(NonNull::new(raw).unwrap_or(NonNull::dangling()))
}

/// C's `CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION or 0, TIMER_ALL_ACCESS)`
/// (core/tick's pacing nap): an unnamed timer, None when it failed (no high-resolution timer before Windows
/// 10).
pub fn waitable_timer_create(high_resolution: bool) -> Option<Handle> {
    let flags = if high_resolution { 0x2 } else { 0 };
    // SAFETY: a plain Windows call with C's arguments.
    handle_of(unsafe { CreateWaitableTimerExW(core::ptr::null_mut(), core::ptr::null(), flags, 0x1F_0003) })
}

/// C's `YieldProcessor()`: the `pause` instruction (a spin wait's hint), nothing else.
#[inline]
pub fn yield_processor() {
    core::hint::spin_loop();
}

/// C's `SwitchToThread()`: true when Windows ran another ready thread.
pub fn switch_to_thread() -> bool {
    // SAFETY: a plain Windows call.
    unsafe { SwitchToThread() != 0 }
}

/// C's `Sleep(milliseconds)`.
pub fn sleep(milliseconds: u32) {
    // SAFETY: a plain Windows call.
    unsafe { Sleep(milliseconds) }
}

impl Handle {
    /// The handle of a HANDLE C hands over (c_api.rs, a neighbour's handle); None for NULL.
    pub fn from_raw(raw: *mut c_void) -> Option<Handle> {
        handle_of(raw)
    }

    /// The raw HANDLE (a status row's hex, a C neighbour's argument).
    pub fn raw(self) -> *mut c_void {
        self.0.as_ptr()
    }

    /// C's `WaitForSingleObject(handle, milliseconds)`: WAIT_SIGNALLED, WAIT_TIMED_OUT or Windows' other answers.
    pub fn wait(self, milliseconds: u32) -> u32 {
        // SAFETY: a plain Windows call on a handle C would pass the same way.
        unsafe { WaitForSingleObject(self.raw(), milliseconds) }
    }

    /// C's `CloseHandle(handle)`: true when Windows closed it. The handle must not be used afterwards.
    pub fn close(self) -> bool {
        // SAFETY: as wait.
        unsafe { CloseHandle(self.raw()) != 0 }
    }

    /// C's `SetThreadIdealProcessor(handle, number)` (core/cpu_home): the previous ideal processor, u32::MAX
    /// ((DWORD)-1) when it failed.
    pub fn set_ideal_processor(self, number: u32) -> u32 {
        // SAFETY: as wait.
        unsafe { SetThreadIdealProcessor(self.raw(), number) }
    }

    /// C's `SuspendThread(handle)`: the previous suspend count (u32::MAX when it failed).
    pub fn suspend(self) -> u32 {
        // SAFETY: as wait.
        unsafe { SuspendThread(self.raw()) }
    }

    /// C's `ResumeThread(handle)`: the previous suspend count (u32::MAX when it failed).
    pub fn resume(self) -> u32 {
        // SAFETY: as wait.
        unsafe { ResumeThread(self.raw()) }
    }

    /// C's `SetThreadPriority(handle, priority)`: true when Windows took it.
    pub fn set_priority(self, priority: i32) -> bool {
        // SAFETY: as wait.
        unsafe { SetThreadPriority(self.raw(), priority) != 0 }
    }

    /// C's `GetThreadTimes(handle, ..)`: the thread's (kernel, user) time in 100 ns, None when it failed.
    pub fn times(self) -> Option<(u64, u64)> {
        let (mut created, mut exited, mut kernel, mut user) = (0u64, 0u64, 0u64, 0u64);
        // SAFETY: as wait; four FILETIMEs (read as counts of 100 ns) on the stack.
        let ok = unsafe { GetThreadTimes(self.raw(), &mut created, &mut exited, &mut kernel, &mut user) };
        (ok != 0).then_some((kernel, user))
    }

    /// C's `SetWaitableTimer(handle, &due, 0, NULL, NULL, FALSE)`, `due_100ns` = C's due.QuadPart (negative:
    /// that many 100 ns from now); wait for it with `wait`. True when Windows set it.
    pub fn set_timer_relative(self, due_100ns: i64) -> bool {
        // SAFETY: as wait; the due time lives on the stack for the call.
        unsafe {
            SetWaitableTimer(self.raw(), &due_100ns, 0, core::ptr::null_mut(), core::ptr::null_mut(), 0) != 0
        }
    }

    /// C's `SetEvent(handle)`: true when Windows set it.
    pub fn set(self) -> bool {
        // SAFETY: as wait.
        unsafe { SetEvent(self.raw()) != 0 }
    }

    /// C's `ResetEvent(handle)`: true when Windows reset it.
    pub fn reset(self) -> bool {
        // SAFETY: as wait.
        unsafe { ResetEvent(self.raw()) != 0 }
    }

    /// C's `ReleaseSemaphore(handle, count, NULL)`: true when Windows released it.
    pub fn release(self, count: i32) -> bool {
        // SAFETY: as wait.
        unsafe { ReleaseSemaphore(self.raw(), count, core::ptr::null_mut()) != 0 }
    }
}
