//! Batch R2's thread calls, read back by test_x4_rust.c (x4/tests/test_x4_rust_threads.h): the freezer, a thread
//! found by its name, a sample of a suspended thread, the yield, an X4 lock entered and left apart.
use core::ffi::c_void;

use crate::Address;
use crate::sync::X4Lock;
use crate::thread;

/// Freeze the others, check that thread `spinner` is among the suspended, that the C counter at `counter` stands
/// still for 20 ms and that every suspended thread gives its Rip; thaw. Answers the number suspended, 0 on a
/// failed check (or when the freeze failed).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_freeze(spinner: u32, counter: *const c_void) -> u64 {
    let counter = Address::new(counter as usize);
    let Some(frozen) = crate::patch::freeze() else { return 0 };
    let before = counter.load_plain::<u64>();
    thread::sleep(20);
    let still = counter.load_plain::<u64>() == before;
    let rips =
        frozen.threads().all(|(handle, _)| handle.context(thread::CONTROL).is_some_and(|c| c.rip() != 0));
    let count = frozen.count() as u64;
    let ok = still && rips && frozen.has(spinner) && !frozen.has(crate::os::thread_id());
    frozen.thaw();
    if ok { count } else { 0 }
}

/// The TLS slot 0 of the one thread named `name` (`length` UTF-16 units, no 0) into `slot`, the last match's id
/// into `id`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_thread_find(name: *const u16, length: usize, slot: *mut u64, id: *mut u32) {
    let found = thread::tls_slot_by_name(crate::ffi::slice(name, length));
    crate::ffi::put(slot, found.slot.map_or(0, |a| a.value() as u64));
    crate::ffi::put(id, found.id);
}

/// A sample of thread `id` (suspended for the look): its Rip and Rsp into `out`; 1 when sampled with a context, 2
/// sampled without one, 0 not sampled. Also one yield.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_thread_sample(id: u32, out: *mut u64) -> u32 {
    thread::yield_now();
    let answer = thread::sample(id, thread::CONTROL | thread::INTEGER, |context| match context {
        Some(c) => {
            crate::ffi::slice_mut(out, 2).copy_from_slice(&[c.rip(), c.rsp()]);
            1
        }
        None => 2,
    });
    answer.unwrap_or(0)
}

/// An X4-style CRITICAL_SECTION at `section`: `step` 0 enters, 1 leaves, 2 tries (answers 1 when entered).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_x4lock(section: *mut c_void, step: u32) -> u32 {
    let lock = X4Lock::at(Address::new(section as usize));
    match step {
        0 => {
            lock.enter();
            1
        }
        1 => {
            lock.leave();
            1
        }
        _ => u32::from(lock.try_enter()),
    }
}
