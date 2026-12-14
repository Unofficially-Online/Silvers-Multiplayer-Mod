//! An address in X4's memory that the facts do not describe as a class yet: a record inside an object, an array
//! element, a registry bucket. Only a value: every read through it is the gate's guarded read, so an address of
//! freed memory reads as None. Each use in a module is counted and goes away when the facts get the class.
use crate::generated::Component;
use crate::mem::{self, Plain};

/// An X4 address (C's `unsigned char *` into X4's memory). Pointer-sized, so C sees it as a pointer.
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash, Debug, Default)]
pub struct Address(usize);

// SAFETY: an address is a plain integer: every bit pattern is a valid value.
unsafe impl Plain for Address {}

impl Address {
    /// C's NULL.
    pub const NULL: Self = Self(0);

    /// The address of a value C handed over (c_api.rs, a callback's argument).
    #[inline(always)]
    pub const fn new(value: usize) -> Self {
        Self(value)
    }

    /// The address of an X4 object.
    #[inline(always)]
    pub fn of(component: Component) -> Self {
        Self(component.ptr() as usize)
    }

    /// The address as a number: a table key, a status row's hex. Never turned back into a pointer by a module.
    #[inline(always)]
    pub const fn value(self) -> usize {
        self.0
    }

    /// C's `p == NULL`.
    #[inline(always)]
    pub const fn is_null(self) -> bool {
        self.0 == 0
    }

    /// The code here as a typed C function pointer, C's `((F)p)` for an entry found at run time (the image base plus
    /// a table's RVA, or a C test's stub there); None for NULL. `F` is the `extern "C" fn` type of that code.
    #[inline]
    pub fn as_c_fn<F: crate::facts::CFn>(self) -> Option<F> {
        const { assert!(size_of::<F>() == size_of::<usize>()) };
        if self.0 == 0 {
            return None;
        }
        // SAFETY: F is an `extern "C" fn` pointer type (CFn is sealed to those, size checked) and the value is not
        // NULL; that the code here has F's prototype is the caller's contract, as for C's cast.
        Some(unsafe { core::mem::transmute_copy(&self.0) })
    }

    /// `bytes` further on (C's `p + bytes`, wrapping as C's pointer arithmetic does on this target).
    #[inline(always)]
    pub const fn offset(self, bytes: usize) -> Self {
        Self(self.0.wrapping_add(bytes))
    }

    /// The value at this address; None when any byte of it is unreadable (C's `read_local(p, &v, sizeof v)`).
    #[inline]
    pub fn read<T: Plain>(self) -> Option<T> {
        mem::read::<T>(self.0 as *const u8)
    }

    /// The bytes at this address into `buffer`; false when any is unreadable (then `buffer` may be partly
    /// written, as C's read_local).
    #[inline]
    pub fn read_into(self, buffer: &mut [u8]) -> bool {
        mem::read_bytes(self.0 as *const u8, buffer)
    }

    /// `out.len()` values from this address on (C's `read_local(p, out, n * sizeof *out)`); false when any byte is
    /// unreadable (then `out` may be partly written).
    #[inline]
    pub fn read_slice<T: Plain>(self, out: &mut [T]) -> bool {
        // SAFETY: a Plain slice is plain bytes; every byte pattern is a valid T, so the guarded copy may fill it.
        let bytes =
            unsafe { core::slice::from_raw_parts_mut(out.as_mut_ptr().cast::<u8>(), size_of_val(out)) };
        mem::read_bytes(self.0 as *const u8, bytes)
    }

    /// The X4 object at this address (None for NULL). No read happens: a handle is only an address.
    #[inline(always)]
    pub fn component(self) -> Option<Component> {
        Component::from_ptr(self.0 as *const u8)
    }

    /// The pointer C sees (c_api.rs only).
    #[inline(always)]
    pub const fn as_c(self) -> *mut u8 {
        self.0 as *mut u8
    }

    /// A plain load at this address, exactly where the C makes one (`*(volatile T *)p`, X4's own field as X4's
    /// code reads it); a fault there faults as C's does.
    #[inline(always)]
    pub fn load_plain<T: Plain>(self) -> T {
        // SAFETY: the module's C makes this same unguarded load here (its contract: a live T; any alignment, as
        // C's x64 code).
        unsafe { crate::mem::load_volatile(self.0 as *const T) }
    }

    /// A plain store at this address, exactly where the C makes one (`*(volatile T *)p = v`).
    #[inline(always)]
    pub fn store_plain<T: Plain>(self, value: T) {
        // SAFETY: the module's C makes this same unguarded store here (its contract: a live T; any alignment).
        unsafe { crate::mem::store_volatile(self.0 as *mut T, value) }
    }

    /// C's InterlockedCompareExchange64(p, new, expected) on a word here: the previous value (lock cmpxchg).
    #[inline(always)]
    pub fn compare_exchange_u64(self, expected: u64, new: u64) -> u64 {
        // SAFETY: the module's C makes this same interlocked access here (an aligned 8-byte word).
        let word = unsafe { core::sync::atomic::AtomicU64::from_ptr(self.0 as *mut u64) };
        let order = core::sync::atomic::Ordering::SeqCst;
        match word.compare_exchange(expected, new, order, order) {
            Ok(previous) | Err(previous) => previous,
        }
    }

    /// C's InterlockedDecrement on an X4 LONG here (e.g. dropping a lookup's reference): the new value.
    #[inline(always)]
    pub fn decrement_i32(self) -> i32 {
        // SAFETY: the module's C makes this same interlocked access here (an aligned 4-byte LONG).
        let word = unsafe { core::sync::atomic::AtomicI32::from_ptr(self.0 as *mut i32) };
        word.fetch_sub(1, core::sync::atomic::Ordering::SeqCst).wrapping_sub(1)
    }

    /// C's InterlockedCompareExchange on an X4 LONG here: `new` in place of `expected` when it still holds it; the
    /// previous value.
    #[inline(always)]
    pub fn compare_exchange_i32(self, expected: i32, new: i32) -> i32 {
        // SAFETY: the module's C makes this same interlocked access here (an aligned 4-byte LONG).
        let word = unsafe { core::sync::atomic::AtomicI32::from_ptr(self.0 as *mut i32) };
        let order = core::sync::atomic::Ordering::SeqCst;
        match word.compare_exchange(expected, new, order, order) {
            Ok(previous) | Err(previous) => previous,
        }
    }

    /// C's InterlockedIncrement on an X4 LONG here: the new value.
    #[inline(always)]
    pub fn increment_i32(self) -> i32 {
        // SAFETY: the module's C makes this same interlocked access here (an aligned 4-byte LONG).
        let word = unsafe { core::sync::atomic::AtomicI32::from_ptr(self.0 as *mut i32) };
        word.fetch_add(1, core::sync::atomic::Ordering::SeqCst).wrapping_add(1)
    }

    /// C's `WriteProcessMemory(GetCurrentProcess(), p, bytes, n, &done) && done == n` (mem::write_bytes): false
    /// instead of a fault when any byte is not writable; code pages are unprotected, restored and flushed by Windows.
    #[inline]
    pub fn write_bytes(self, bytes: &[u8]) -> bool {
        mem::write_bytes(self.0 as *mut u8, bytes)
    }

    /// `value`'s bytes written here as `write_bytes` writes them (C's WriteProcessMemory of `sizeof v` bytes).
    #[inline]
    pub fn write<T: Plain>(self, value: T) -> bool {
        // SAFETY: a Plain value is plain bytes, read for its size while it lives on this frame.
        let bytes = unsafe { core::slice::from_raw_parts((&raw const value).cast::<u8>(), size_of::<T>()) };
        mem::write_bytes(self.0 as *mut u8, bytes)
    }

    /// C's InterlockedCompareExchange64(p, 0, 0) used as a read: a SeqCst load of the word here.
    #[inline(always)]
    pub fn load_seqcst_u64(self) -> u64 {
        // SAFETY: as compare_exchange_u64.
        let word = unsafe { core::sync::atomic::AtomicU64::from_ptr(self.0 as *mut u64) };
        word.load(core::sync::atomic::Ordering::SeqCst)
    }

    /// C's InterlockedExchange64 / InterlockedExchangePointer on a word here (lock xchg): the previous value.
    #[inline(always)]
    pub fn exchange_u64(self, value: u64) -> u64 {
        // SAFETY: as compare_exchange_u64.
        let word = unsafe { core::sync::atomic::AtomicU64::from_ptr(self.0 as *mut u64) };
        word.swap(value, core::sync::atomic::Ordering::SeqCst)
    }

    /// C's InterlockedExchangePointer(p, value) of a pointer word here (a stand-in camera's view point published
    /// to X4's readers): the previous pointer.
    #[inline(always)]
    pub fn exchange_address(self, value: Address) -> Address {
        Address(self.exchange_u64(value.0 as u64) as usize)
    }
}

impl From<Component> for Address {
    #[inline(always)]
    fn from(component: Component) -> Self {
        Self::of(component)
    }
}
