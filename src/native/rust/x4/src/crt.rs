//! The C runtime's own algorithms where their exact behaviour shows: sorting (qsort is not stable: the order of
//! equal keys is the algorithm's), binary search, number parsing. Each calls UCRT, as the C unit does.
use core::ffi::{c_char, c_int, c_void};

unsafe extern "C" {
    fn qsort_s(
        base: *mut c_void,
        count: usize,
        size: usize,
        compare: extern "C" fn(*mut c_void, *const c_void, *const c_void) -> c_int,
        context: *mut c_void,
    );
    fn bsearch_s(
        key: *const c_void,
        base: *const c_void,
        count: usize,
        size: usize,
        compare: extern "C" fn(*mut c_void, *const c_void, *const c_void) -> c_int,
        context: *mut c_void,
    ) -> *mut c_void;
    fn strtod(text: *const c_char, end: *mut *mut c_char) -> f64;
}

extern "C" fn compare_items<T, F: Fn(&T, &T) -> i32>(
    context: *mut c_void,
    a: *const c_void,
    b: *const c_void,
) -> c_int {
    // SAFETY: context is the &F `sort` passes; a and b point at elements of the slice being sorted.
    unsafe { (*context.cast::<F>())(&*a.cast::<T>(), &*b.cast::<T>()) }
}

/// C's `qsort(items, count, sizeof *items, compare)`: UCRT's own algorithm (qsort_s, the same code with a
/// context), so equal keys end in C's order. `compare` answers as the C comparator does (its sign counts); port
/// the C comparator's arithmetic as it is.
pub fn sort<T: Copy, F: Fn(&T, &T) -> i32>(items: &mut [T], compare: F) {
    if items.len() < 2 || size_of::<T>() == 0 {
        return;
    }
    // SAFETY: UCRT sorts `items` in place by bytewise swaps of whole elements (T is Copy: plain data) and calls
    // compare_items with our context, which outlives the call.
    unsafe {
        qsort_s(
            items.as_mut_ptr().cast(),
            items.len(),
            size_of::<T>(),
            compare_items::<T, F>,
            (&raw const compare).cast_mut().cast(),
        )
    }
}

extern "C" fn compare_key<K, T, F: Fn(&K, &T) -> i32>(
    context: *mut c_void,
    a: *const c_void,
    b: *const c_void,
) -> c_int {
    // SAFETY: context is the &F `search` passes; a is the key, b an element of the slice.
    unsafe { (*context.cast::<F>())(&*a.cast::<K>(), &*b.cast::<T>()) }
}

/// C's `bsearch(&key, items, count, sizeof *items, compare)`: UCRT's own search (which equal element it finds is
/// the algorithm's); the index of the element found.
pub fn search<K, T, F: Fn(&K, &T) -> i32>(key: &K, items: &[T], compare: F) -> Option<usize> {
    if items.is_empty() || size_of::<T>() == 0 {
        return None;
    }
    // SAFETY: UCRT reads elements of `items` and calls compare_key with our context, which outlives the call.
    let found = unsafe {
        bsearch_s(
            (key as *const K).cast(),
            items.as_ptr().cast(),
            items.len(),
            size_of::<T>(),
            compare_key::<K, T, F>,
            (&raw const compare).cast_mut().cast(),
        )
    };
    if found.is_null() {
        return None;
    }
    Some((found as usize - items.as_ptr() as usize) / size_of::<T>())
}

/// C's `strtod(text, &end)` on a NUL-terminated byte string of ours: the value and how many bytes it used.
pub fn parse_f64(text: &[u8]) -> (f64, usize) {
    if !text.contains(&0) {
        return (0.0, 0);
    }
    let mut end: *mut c_char = core::ptr::null_mut();
    // SAFETY: text holds a 0 (checked), so strtod stops inside it.
    let value = unsafe { strtod(text.as_ptr().cast(), &mut end) };
    (value, end as usize - text.as_ptr() as usize)
}
