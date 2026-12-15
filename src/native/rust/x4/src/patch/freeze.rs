//! The thread freezer: every other thread of the process suspended while this one rewrites X4's code (or a
//! thread's MXCSR), then all resumed. C's pmath_freeze / pmath_thaw (determinism/float/portable_math.h), call for
//! call: the page-protection lock (x4/code_protect.h, through the bridge) is taken before the first suspend and
//! left after the last resume, so no suspended thread holds it; NtGetNextThread passes repeat until one finds no
//! thread not yet suspended (16 passes at most); no heap between freeze and thaw.
use core::cell::UnsafeCell;
use core::ffi::c_void;
use core::sync::atomic::{AtomicUsize, Ordering};

use crate::bridge;
use crate::thread::Handle;

/// The most threads one freeze suspends (C's PMATH_MAX_THREADS); one more and the freeze gives up.
pub const MAX_THREADS: usize = 4096;
/// The passes over the process's threads before the freeze gives up.
const PASSES: usize = 16;
/// NtGetNextThread's rights: suspend and resume, get and set the context, query information.
const RIGHTS: u32 = 0x2 | 0x8 | 0x10 | 0x40;

/// NtGetNextThread (ntdll, looked up by name once, as C caches it).
type NextFn = unsafe extern "system" fn(*mut c_void, *mut c_void, u32, u32, u32, *mut *mut c_void) -> i32;

#[cfg(windows)]
unsafe extern "system" {
    fn GetModuleHandleW(name: *const u16) -> *mut c_void;
    fn GetProcAddress(module: *mut c_void, name: *const core::ffi::c_char) -> *mut c_void;
    fn GetThreadId(thread: *mut c_void) -> u32;
}
#[cfg(not(windows))]
use crate::platform::win32::{GetModuleHandleW, GetProcAddress, GetThreadId};

/// The suspended threads' handles and ids (C's pmath_frozen / pmath_frozen_ids / pmath_frozen_count).
struct Table {
    handles: [*mut c_void; MAX_THREADS],
    ids: [u32; MAX_THREADS],
    count: usize,
}

/// The one table of the process, used only by the thread that holds the page-protection lock.
struct Shelf(UnsafeCell<Table>);

// SAFETY: the table is read and written only between x4c_cprot_enter and x4c_cprot_leave, i.e. by the one thread
// that holds the page-protection lock (an exclusive SRWLOCK in C); every other thread waits for it.
unsafe impl Sync for Shelf {}

static TABLE: Shelf = Shelf(UnsafeCell::new(Table {
    handles: [core::ptr::null_mut(); MAX_THREADS],
    ids: [0; MAX_THREADS],
    count: 0,
}));

/// NtGetNextThread once found (0 = not looked up or missing: C looks again on the next freeze).
static NEXT: AtomicUsize = AtomicUsize::new(0);

/// The table, for the lock holder only.
#[allow(clippy::mut_from_ref)]
fn table() -> &'static mut Table {
    // SAFETY: called only while this thread holds the page-protection lock (freeze, Frozen's methods, thaw), and
    // never while another reference from this function is alive (each use is one short statement or loop).
    unsafe { &mut *TABLE.0.get() }
}

/// Every other thread of the process suspended, the page-protection lock held: the freeze. Thawed by `thaw` or
/// when dropped. Not nested (one table, as C's).
pub struct Frozen {
    _private: (),
}

/// C's pmath_freeze: Some(the freeze) with every other thread suspended; None with nothing suspended and the lock
/// not held (NtGetNextThread missing, more than MAX_THREADS threads, or 16 passes that kept finding new threads).
pub fn freeze() -> Option<Frozen> {
    let next = next_thread()?;
    // SAFETY: the C library's lock pair (reentrant per thread), left in thaw.
    unsafe { bridge::x4c_cprot_enter() };
    let frozen = Frozen { _private: () };
    let me = crate::os::thread_id();
    table().count = 0;
    for _ in 0..PASSES {
        match frozen.pass(next, me) {
            Some(0) => return Some(frozen),
            Some(_) => {}
            None => return None, // frozen drops: thaw
        }
    }
    None
}

/// NtGetNextThread from ntdll, looked up until found (C's static `next`).
fn next_thread() -> Option<NextFn> {
    let mut at = NEXT.load(Ordering::Relaxed);
    if at == 0 {
        let ntdll: [u16; 10] = [110, 116, 100, 108, 108, 46, 100, 108, 108, 0]; // L"ntdll.dll"
        // SAFETY: NUL-terminated names that live for the calls; GetProcAddress fails on a null module.
        at =
            unsafe { GetProcAddress(GetModuleHandleW(ntdll.as_ptr()), c"NtGetNextThread".as_ptr()) } as usize;
        NEXT.store(at, Ordering::Relaxed);
    }
    // SAFETY: a nonzero value is NtGetNextThread's address, with the signature ntdll exports it with.
    (at != 0).then(|| unsafe { core::mem::transmute::<usize, NextFn>(at) })
}

impl Frozen {
    /// One pass over the process's threads: suspend each one not yet suspended; the number added, or None when
    /// the table is full (C closes the cursor and thaws; here the caller's drop thaws).
    fn pass(&self, next: NextFn, me: u32) -> Option<usize> {
        let (mut cursor, mut kept, mut added) = (core::ptr::null_mut::<c_void>(), false, 0usize);
        let mut found = core::ptr::null_mut::<c_void>();
        // SAFETY: NtGetNextThread over our own process from the cursor (null = the first) with an out-handle.
        while unsafe { next(crate::os::GetCurrentProcess(), cursor, RIGHTS, 0, 0, &mut found) } >= 0 {
            if !cursor.is_null() && !kept {
                close(cursor);
            }
            cursor = found;
            kept = false;
            // SAFETY: the handle NtGetNextThread just opened.
            let id = unsafe { GetThreadId(found) };
            if id == 0 || id == me || self.has(id) {
                continue;
            }
            if table().count >= MAX_THREADS {
                close(cursor);
                return None;
            }
            let Some(thread) = Handle::from_raw(found) else { continue };
            if thread.suspend() == u32::MAX {
                continue; // exiting
            }
            let t = table();
            t.handles[t.count] = found;
            t.ids[t.count] = id;
            t.count += 1;
            kept = true;
            added += 1;
        }
        if !cursor.is_null() && !kept {
            close(cursor);
        }
        Some(added)
    }

    /// The number of suspended threads (C's pmath_frozen_count; the caller keeps any maximum it reports).
    pub fn count(&self) -> usize {
        table().count
    }

    /// Thread `id` is one of the suspended (C's pmath_is_frozen).
    pub fn has(&self, id: u32) -> bool {
        let t = table();
        t.ids[..t.count].contains(&id)
    }

    /// The suspended threads in C's order: (handle, thread id), for GetThreadContext / SetThreadContext.
    pub fn threads(&self) -> impl Iterator<Item = (Handle, u32)> + '_ {
        (0..self.count()).filter_map(|i| {
            let t = table();
            Handle::from_raw(t.handles[i]).map(|h| (h, t.ids[i]))
        })
    }

    /// C's pmath_thaw: every suspended thread resumed and its handle closed, in C's order, then the lock left.
    pub fn thaw(self) {}
}

impl Drop for Frozen {
    /// The thaw.
    fn drop(&mut self) {
        let t = table();
        for i in 0..t.count {
            if let Some(thread) = Handle::from_raw(t.handles[i]) {
                thread.resume();
                thread.close();
            }
        }
        t.count = 0;
        // SAFETY: the lock entered in freeze by this thread.
        unsafe { bridge::x4c_cprot_leave() };
    }
}

/// CloseHandle on a raw handle of the walk.
fn close(raw: *mut c_void) {
    if let Some(handle) = Handle::from_raw(raw) {
        handle.close();
    }
}
