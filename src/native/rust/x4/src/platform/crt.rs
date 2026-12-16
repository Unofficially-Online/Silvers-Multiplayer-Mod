//! The Microsoft C runtime's qsort_s / bsearch_s / _msize, for the builds that are not Windows.
//!
//! The gate sorts and searches its own records with these; a Linux player must put tied records in the same order
//! and find the same one of several equal keys as a Windows player, so both follow the steps of Microsoft's C
//! runtime (median-of-three quicksort, selection sort at 8 elements and below, the smaller part first), not glibc's.
#![allow(
    non_snake_case,
    unsafe_op_in_unsafe_fn,
    clippy::undocumented_unsafe_blocks,
    clippy::missing_safety_doc
)]

use core::ffi::{c_int, c_void};

type Compare = extern "C" fn(*mut c_void, *const c_void, *const c_void) -> c_int;

/// Below this many elements a part is selection-sorted.
const CUTOFF: usize = 8;

unsafe fn swap(a: *mut u8, b: *mut u8, width: usize) {
    if a != b {
        for i in 0..width {
            core::ptr::swap(a.add(i), b.add(i));
        }
    }
}

/// The selection sort of [lo, hi] (inclusive): the largest to the end, repeatedly; the first of equal maxima stays.
unsafe fn short_sort(lo: *mut u8, mut hi: *mut u8, width: usize, compare: Compare, context: *mut c_void) {
    while hi > lo {
        let mut max = lo;
        let mut p = lo.add(width);
        while p <= hi {
            if compare(context, p.cast(), max.cast()) > 0 {
                max = p;
            }
            p = p.add(width);
        }
        swap(max, hi, width);
        hi = hi.sub(width);
    }
}

pub(crate) unsafe extern "C" fn qsort_s(
    base: *mut c_void,
    count: usize,
    width: usize,
    compare: Compare,
    context: *mut c_void,
) {
    if count < 2 || width == 0 {
        return;
    }
    let mut lo_stack = [core::ptr::null_mut::<u8>(); 64];
    let mut hi_stack = [core::ptr::null_mut::<u8>(); 64];
    let mut depth = 0usize;
    let mut lo = base as *mut u8;
    let mut hi = lo.add(width * (count - 1));
    loop {
        let size = (hi as usize - lo as usize) / width + 1;
        let mut next = false;
        if size <= CUTOFF {
            short_sort(lo, hi, width, compare, context);
        } else {
            let mut mid = lo.add((size / 2) * width);
            if compare(context, lo.cast(), mid.cast()) > 0 {
                swap(lo, mid, width);
            }
            if compare(context, lo.cast(), hi.cast()) > 0 {
                swap(lo, hi, width);
            }
            if compare(context, mid.cast(), hi.cast()) > 0 {
                swap(mid, hi, width);
            }
            let mut loguy = lo;
            let mut higuy = hi;
            loop {
                if mid > loguy {
                    loop {
                        loguy = loguy.add(width);
                        if !(loguy < mid && compare(context, loguy.cast(), mid.cast()) <= 0) {
                            break;
                        }
                    }
                }
                if mid <= loguy {
                    loop {
                        loguy = loguy.add(width);
                        if !(loguy <= hi && compare(context, loguy.cast(), mid.cast()) <= 0) {
                            break;
                        }
                    }
                }
                loop {
                    higuy = higuy.sub(width);
                    if !(higuy > mid && compare(context, higuy.cast(), mid.cast()) > 0) {
                        break;
                    }
                }
                if higuy < loguy {
                    break;
                }
                swap(loguy, higuy, width);
                if mid == higuy {
                    mid = loguy;
                }
            }
            higuy = higuy.add(width);
            if mid < higuy {
                loop {
                    higuy = higuy.sub(width);
                    if !(higuy > mid && compare(context, higuy.cast(), mid.cast()) == 0) {
                        break;
                    }
                }
            }
            if mid >= higuy {
                loop {
                    higuy = higuy.sub(width);
                    if !(higuy > lo && compare(context, higuy.cast(), mid.cast()) == 0) {
                        break;
                    }
                }
            }
            if higuy as usize - lo as usize >= hi as usize - loguy as usize {
                if lo < higuy {
                    lo_stack[depth] = lo;
                    hi_stack[depth] = higuy;
                    depth += 1;
                }
                if loguy < hi {
                    lo = loguy;
                    next = true;
                }
            } else {
                if loguy < hi {
                    lo_stack[depth] = loguy;
                    hi_stack[depth] = hi;
                    depth += 1;
                }
                if lo < higuy {
                    hi = higuy;
                    next = true;
                }
            }
        }
        if next {
            continue;
        }
        if depth == 0 {
            return;
        }
        depth -= 1;
        lo = lo_stack[depth];
        hi = hi_stack[depth];
    }
}

pub(crate) unsafe extern "C" fn bsearch_s(
    key: *const c_void,
    base: *const c_void,
    count: usize,
    width: usize,
    compare: Compare,
    context: *mut c_void,
) -> *mut c_void {
    if count == 0 || width == 0 {
        return core::ptr::null_mut();
    }
    let mut num = count;
    let mut lo = base as *const u8;
    let mut hi = lo.add((num - 1) * width);
    while lo <= hi {
        let half = num / 2;
        if half != 0 {
            let mid = lo.add(if num & 1 != 0 { half } else { half - 1 } * width);
            let result = compare(context, key, mid.cast());
            if result == 0 {
                return mid as *mut c_void;
            } else if result < 0 {
                if mid == lo {
                    break;
                }
                hi = mid.sub(width);
                num = if num & 1 != 0 { half } else { half - 1 };
            } else {
                lo = mid.add(width);
                num = half;
            }
        } else if num != 0 {
            return if compare(context, key, lo.cast()) != 0 {
                core::ptr::null_mut()
            } else {
                lo as *mut c_void
            };
        } else {
            break;
        }
    }
    core::ptr::null_mut()
}

unsafe extern "C" {
    fn malloc_usable_size(block: *mut c_void) -> usize;
}

/// glibc knows the usable size of a block (at least what was asked), not the size asked as _msize does.
pub(crate) unsafe extern "C" fn _msize(block: *mut c_void) -> usize {
    malloc_usable_size(block)
}
