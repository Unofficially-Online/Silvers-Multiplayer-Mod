//! Batch R6, read back by test_x4_near.c (x4/tests/test_x4_near_regions.h test_xr_r6) against C's own answers:
//! a return-address entry of four register arguments (its own frame, unwound through), c_api's
//! `#[return_address]` functions, the scoped worker pool (deflate), HeapReAlloc, a CRITICAL_SECTION initialized
//! on our memory.
use core::ffi::{c_int, c_void};
use core::sync::atomic::{AtomicU32, AtomicUsize, Ordering};

use crate::Address;
use crate::sync::X4Lock;
use crate::thread;

/// 1 when the last `return_body4` found its own return address in a stack walk from inside it (the entry's frame
/// unwinds), else 0.
static WALKED: AtomicU32 = AtomicU32::new(0);

/// The body behind `x4_test_return_entry4`: X4's four arguments, then the return address the entry stored.
extern "C" fn return_body4(a: u32, b: u32, c: u32, d: u32, ret: Address) -> usize {
    let mut frames = [core::ptr::null_mut::<c_void>(); 8];
    let found = crate::os::capture_rtl(0, &mut frames);
    let walked = frames[..found].iter().any(|&frame| frame as usize == ret.value());
    WALKED.store(u32::from(walked), Ordering::Relaxed);
    ret.value() ^ (a as usize) ^ ((b as usize) << 8) ^ ((c as usize) << 16) ^ ((d as usize) << 24)
}
crate::return_address_hook!(x4_test_return_entry4, return_body4, 4);

/// Whether the last four-argument body's stack walk passed through the entry's frame to its caller.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_return_walked() -> c_int {
    WALKED.load(Ordering::Relaxed) as c_int
}

/// c_api's `#[return_address]` form (a module's C interface: the C name is the entry, the prototype without `ret`).
mod api {
    use crate::Address;

    /// The one-argument answer: the return address mixed with X4's argument.
    fn one(x: u32, ret: Address) -> usize {
        ret.value() ^ x as usize
    }

    /// The four-argument answer, as return_body4's.
    fn four(a: u32, b: u32, c: u32, d: u32, ret: Address) -> usize {
        ret.value() ^ (a as usize) ^ ((b as usize) << 8) ^ ((c as usize) << 16) ^ ((d as usize) << 24)
    }

    crate::c_api! {
        module "x4/selftest/r6" prefix x4test6;
        functions {
            #[return_address] fn ra_one(x: u32, ret: Address) -> usize = one(x, ret);
            #[return_address] fn ra_four(a: u32, b: u32, c: u32, d: u32, ret: Address) -> usize = four(a, b, c, d, ret);
        }
    }
}

/// thread::scoped as deflate's gzd_gzip: `helpers` threads and the caller take numbers 0..count from one shared
/// counter, each number once; the sum of (number + 1) over every number taken, plus `beside`'s answer 1000000
/// times; the distinct threads that took a number in `threads`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_scoped(helpers: u32, count: u32, threads: *mut u32) -> u64 {
    let next = AtomicU32::new(0);
    let sum = AtomicUsize::new(0);
    let ids: [AtomicU32; 64] = [const { AtomicU32::new(0) }; 64];
    let work = || {
        let me = crate::os::thread_id();
        loop {
            let k = next.fetch_add(1, Ordering::SeqCst);
            if k >= count {
                return;
            }
            sum.fetch_add(k as usize + 1, Ordering::SeqCst);
            // note this thread once (a slow piece of work, so the helpers get a share)
            for slot in &ids {
                match slot.compare_exchange(0, me, Ordering::SeqCst, Ordering::SeqCst) {
                    Ok(_) => break,
                    Err(held) if held == me => break,
                    Err(_) => {}
                }
            }
            thread::sleep(1);
        }
    };
    let beside = thread::scoped(helpers, &work, || 7u64);
    let distinct = ids.iter().filter(|slot| slot.load(Ordering::SeqCst) != 0).count() as u32;
    crate::ffi::put(threads, distinct);
    sum.load(Ordering::SeqCst) as u64 + beside * 1_000_000
}

/// os::heap_alloc of 16 bytes 0..15, heap_realloc to `bytes`: 1 when the kept bytes survived (-2: refused), freed.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_heap_realloc(bytes: usize) -> c_int {
    let Some(block) = crate::os::heap_alloc(16) else {
        return -1;
    };
    for i in 0..16u8 {
        block.offset(usize::from(i)).store_plain::<u8>(i);
    }
    let Some(grown) = crate::os::heap_realloc(block, bytes) else {
        crate::os::heap_free(block);
        return -2;
    };
    let kept = (0..16u8).take(bytes).all(|i| grown.offset(usize::from(i)).load_plain::<u8>() == i);
    crate::os::heap_free(grown);
    c_int::from(kept)
}

/// X4Lock::initialize on `section` (our memory), then try_enter / leave through X4Lock: 1 when entered.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_lock_initialize(section: *mut c_void) -> c_int {
    let lock = X4Lock::at(Address::new(section as usize));
    lock.initialize();
    let entered = lock.try_enter();
    if entered {
        lock.leave();
    }
    c_int::from(entered)
}

/// The return address the rbx entry's caller (the C test's helper) leaves; set by the test before the call.
static RBX_CALLER_RETURN: AtomicUsize = AtomicUsize::new(0);

/// The test's helper's return label, so the body's stack walk can look for it.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_rbx_expect(caller_return: usize) {
    RBX_CALLER_RETURN.store(caller_return, Ordering::Relaxed);
    WALKED.store(0, Ordering::Relaxed);
}

/// The body behind `x4_test_rbx_entry2`: four register and two stack arguments, the caller's rbx in and out.
extern "C" fn rbx_body2(a: u64, b: u64, c: u64, d: u64, e: u64, f: u64, rbx: &mut usize) -> u64 {
    let mut frames = [core::ptr::null_mut::<c_void>(); 8];
    let found = crate::os::capture_rtl(0, &mut frames);
    let wanted = RBX_CALLER_RETURN.load(Ordering::Relaxed);
    let walked = frames[..found].iter().any(|&frame| frame as usize == wanted);
    WALKED.store(u32::from(walked), Ordering::Relaxed);
    let old = *rbx as u64;
    *rbx ^= 0x5a5a;
    a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 1000 * old
}
crate::rbx_entry!(x4_test_rbx_entry2, rbx_body2, 2);

/// The body behind `x4_test_rbx_entry0`: four register arguments, the caller's rbx in and out.
extern "C" fn rbx_body0(a: u64, b: u64, c: u64, d: u64, rbx: &mut usize) -> u64 {
    let old = *rbx as u64;
    *rbx += 2;
    a + 2 * b + 3 * c + 4 * d + 1000 * old
}
crate::rbx_entry!(x4_test_rbx_entry0, rbx_body0, 0);

/// The body behind `x4_test_rbx_entry3`: four register and three stack arguments, the caller's rbx in and out.
extern "C" fn rbx_body3(a: u64, b: u64, c: u64, d: u64, e: u64, f: u64, g: u64, rbx: &mut usize) -> u64 {
    let old = *rbx as u64;
    *rbx = 7;
    a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 1000 * old
}
crate::rbx_entry!(x4_test_rbx_entry3, rbx_body3, 3);

/// The body behind `x4_test_rbx_entry1`: four register and one stack argument, the caller's rbx in and out.
extern "C" fn rbx_body1(a: u64, b: u64, c: u64, d: u64, e: u64, rbx: &mut usize) -> u64 {
    let old = *rbx as u64;
    *rbx = 9;
    a + 2 * b + 3 * c + 4 * d + 5 * e + 1000 * old
}
crate::rbx_entry!(x4_test_rbx_entry1, rbx_body1, 1);
