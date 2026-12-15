//! Register the permanent table in place. Even a failed lookup does not undo a successful add.
use crate::{Ptr, os, sync};

type Add = unsafe extern "system" fn(*mut Function, u32, u64) -> u8;

/// The x64 RUNTIME_FUNCTION fields, relative to the registered table base.
#[repr(C)]
#[derive(Clone, Copy)]
pub(crate) struct Function {
    pub(crate) begin: u32,
    pub(crate) end: u32,
    pub(crate) data: u32,
}

#[cfg(windows)]
unsafe extern "system" {
    /// Register a permanent x64 table relative to its allocation base.
    pub(crate) fn RtlAddFunctionTable(function: *mut Function, count: u32, base: u64) -> u8;
}
#[cfg(not(windows))]
pub(crate) use crate::platform::win32::{RtlAddFunctionTable};

unsafe extern "C" {
    /// Validate and register the slot through the selected engine implementation.
    fn x4thuw_thunk_unwind_prepare_using(offset: u32, add: Add) -> i32;
}

/// Select the native registration callback for a normal install.
#[unsafe(no_mangle)]
extern "C" fn thunk_unwind_prepare(offset: u32) -> i32 {
    // SAFETY: the engine checks the recipe before calling the supplied Windows registration function.
    unsafe { x4thuw_thunk_unwind_prepare_using(offset, RtlAddFunctionTable) }
}

/// Acquire before reading the page pointer. The engine validates the slot before calling finish.
#[unsafe(no_mangle)]
extern "C" fn x4b5_begin_registration(lock: Ptr, page: *const *mut u8) -> u64 {
    // SAFETY: both addresses name C statics. The paired finish releases the same lock.
    unsafe {
        sync::AcquireSRWLockExclusive(lock);
        page.read() as u64
    }
}

/// Windows must find this exact record at this base, not another entry covering the same address.
pub(crate) fn covers(function: *mut Function, base: u64, pc: u64) -> bool {
    let mut found = 0;
    // SAFETY: the base output lives through the query. No history table is supplied.
    let record = unsafe { os::RtlLookupFunctionEntry(pc, &mut found, core::ptr::null_mut()) };
    record == function.cast() && found == base
}

/// Add at most once and check the first and last covered bytes in that order.
fn register(function: *mut Function, registered: *mut u64, base: u64, add: Add) -> bool {
    // SAFETY: the lock protects the validated permanent table and its matching base word.
    unsafe {
        if registered.read() == 0 {
            if add(function, 1, base) == 0 {
                return false;
            }
            registered.write(base);
        }
        covers(function, base, base.wrapping_add((*function).begin.into()))
            && covers(function, base, base.wrapping_add((*function).end.into()).wrapping_sub(1))
    }
}

/// Every result, including refusal by the validator, leaves the registration lock.
#[unsafe(no_mangle)]
extern "C" fn x4b5_finish_registration(
    lock: Ptr,
    function: *mut Function,
    registered: *mut u64,
    base: u64,
    add: Add,
    valid: i32,
) -> i32 {
    let ok = valid != 0 && register(function, registered, base, add);
    // SAFETY: begin acquired this lock on this thread before the slot checks.
    unsafe { sync::ReleaseSRWLockExclusive(lock) };
    i32::from(ok)
}
