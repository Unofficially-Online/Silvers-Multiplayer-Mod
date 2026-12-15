//! The C runtime's own algorithms where their exact behaviour shows: sorting (qsort is not stable: the order of
//! equal keys is the algorithm's), binary search, number parsing, and blocks of the C heap that C reads or frees by
//! pointer (`CBlock`). Each calls UCRT, as the C unit does.
use core::ffi::{c_char, c_int, c_void};
use core::ptr::NonNull;

use crate::mem::Plain;

#[cfg(windows)]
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
    fn _msize(block: *mut c_void) -> usize;
}
#[cfg(not(windows))]
unsafe extern "C" {
    fn strtod(text: *const c_char, end: *mut *mut c_char) -> f64;
}
#[cfg(not(windows))]
use crate::platform::crt::{_msize, bsearch_s, qsort_s};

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

/// A block of the C heap (C's `malloc`) of `T` records whose count is known only at run time: userdata's shadow
/// strings and key list, which C reads by pointer and frees with `free`. A State field `Cell<Option<CBlock<T>>>` is
/// C's `T *` (null: none). The room is the block's own (UCRT's `_msize`), so no count the module keeps can reach
/// past it; the module keeps its count as C does. malloc, realloc and free are mem_count's counting wrappers
/// (the gate's x4c_malloc / x4c_realloc / x4c_free) as every C module's: memory_status counts the blocks.
#[repr(transparent)]
pub struct CBlock<T: Plain>(NonNull<T>);

impl<T: Plain> Clone for CBlock<T> {
    fn clone(&self) -> Self {
        *self
    }
}
impl<T: Plain> Copy for CBlock<T> {}

// SAFETY: a block of plain records; the module's thread rule decides who touches it, as in C.
unsafe impl<T: Plain> Sync for CBlock<T> {}
// SAFETY: as above.
unsafe impl<T: Plain> Send for CBlock<T> {}

impl<T: Plain> CBlock<T> {
    /// C's `malloc(count * sizeof(T))`: the bytes as malloc leaves them (any bytes are a T: plain data); None when
    /// the heap refuses or the size overflows (C's NULL).
    pub fn allocate(count: usize) -> Option<Self> {
        let bytes = count.checked_mul(size_of::<T>())?;
        // SAFETY: a fresh block; malloc answers NULL on failure.
        NonNull::new(unsafe { crate::bridge::x4c_malloc(bytes) }.cast::<T>()).map(Self)
    }

    /// C's `realloc(block, count * sizeof(T))`: the grown (or moved) block, its first records kept; None when the
    /// heap refuses or the size overflows, and then this block is still the module's, unchanged (C's `grown ==
    /// NULL`). On success the old handle must not be used again.
    pub fn resize(self, count: usize) -> Option<Self> {
        let bytes = count.checked_mul(size_of::<T>())?;
        // SAFETY: our block of the C heap; realloc answers NULL and leaves it alone on failure.
        let moved = unsafe { crate::bridge::x4c_realloc(self.0.as_ptr().cast(), bytes) };
        NonNull::new(moved.cast::<T>()).map(Self)
    }

    /// How many records the block holds (UCRT's `_msize` / sizeof(T); at least the count asked for).
    pub fn room(self) -> usize {
        // SAFETY: our live block of the C heap.
        (unsafe { _msize(self.0.as_ptr().cast()) }) / size_of::<T>().max(1)
    }

    /// Record `i` (an index past the room ends the process, where C would read past the block).
    pub fn at(self, i: usize) -> T {
        self.with(|all| all[i])
    }

    /// Store record `i`.
    pub fn set_at(self, i: usize, value: T) {
        self.with_mut(|all| all[i] = value)
    }

    /// The whole room as a slice for `body` (one user at a time by the module's thread rule; never nested).
    pub fn with<R>(self, body: impl FnOnce(&[T]) -> R) -> R {
        let room = self.room();
        // SAFETY: our own live block of `room` plain records.
        body(unsafe { core::slice::from_raw_parts(self.0.as_ptr(), room) })
    }

    /// The whole room as a mutable slice for `body` (as with).
    pub fn with_mut<R>(self, body: impl FnOnce(&mut [T]) -> R) -> R {
        let room = self.room();
        // SAFETY: as with; the module's thread rule makes this the only reference for the call.
        body(unsafe { core::slice::from_raw_parts_mut(self.0.as_ptr(), room) })
    }

    /// C's `free(block)`: the block is gone (the caller drops every copy of the handle).
    pub fn free(self) {
        // SAFETY: our block of the C heap, given back once.
        unsafe { crate::bridge::x4c_free(self.0.as_ptr().cast()) }
    }

    /// A block C hands over (a C pointer of the C heap): c_api.rs and the core only.
    #[inline]
    pub fn from_c(block: *mut T) -> Option<Self> {
        NonNull::new(block).map(Self)
    }

    /// The address C sees (`T *`).
    #[inline]
    pub const fn as_ptr(self) -> *mut T {
        self.0.as_ptr()
    }
}

impl CBlock<c_char> {
    /// A 0-ended copy of `text` on the C heap (udv_dup after its strnlen): `malloc(len + 1)`, the bytes, a 0; None
    /// when the heap refuses (C's NULL).
    pub fn copy_text(text: &[u8]) -> Option<Self> {
        let block = Self::allocate(text.len().checked_add(1)?)?;
        block.with_mut(|room| {
            for (to, &from) in room.iter_mut().zip(text) {
                *to = from as c_char;
            }
            room[text.len()] = 0;
        });
        Some(block)
    }

    /// The text up to its first 0 (C's strlen; the whole room when it holds no 0) for `body`.
    pub fn with_text<R>(self, body: impl FnOnce(&[u8]) -> R) -> R {
        let room = self.room();
        // SAFETY: our own live block of `room` bytes; c_char and u8 have one layout.
        let bytes = unsafe { core::slice::from_raw_parts(self.0.as_ptr().cast::<u8>().cast_const(), room) };
        let length = bytes.iter().position(|&b| b == 0).unwrap_or(room);
        body(&bytes[..length])
    }
}

// SAFETY: CBlock is a transparent non-null pointer, so Option<CBlock<T>> is C's nullable `T *`.
unsafe impl<T: Plain> crate::c::SameLayout<*mut T> for Option<CBlock<T>> {}
