//! Tables of our own records in memory we allocate, as C modules VirtualAlloc them at arming: zeroed, committed
//! read-write, and NULL until then. A State field `Cell<Option<OwnTable<T, N>>>` is C's `T *` (pointer-sized), so C
//! code and tests that test or read the pointer see the same thing.
use core::ptr::NonNull;

use crate::c::CellStruct;
use crate::mem::Plain;
use crate::os;

/// A table of `N` records of ours, allocated by `allocate` and kept for good (or until `release`).
#[repr(transparent)]
pub struct OwnTable<T: Plain, const N: usize>(NonNull<[T; N]>);

impl<T: Plain, const N: usize> Clone for OwnTable<T, N> {
    fn clone(&self) -> Self {
        *self
    }
}
impl<T: Plain, const N: usize> Copy for OwnTable<T, N> {}

// SAFETY: the table is our own memory; its records are read and written by plain loads and stores under the
// module's thread rule, as C's table is (the same rule as x4::Cell).
unsafe impl<T: Plain, const N: usize> Sync for OwnTable<T, N> {}
// SAFETY: as above.
unsafe impl<T: Plain, const N: usize> Send for OwnTable<T, N> {}

impl<T: Plain, const N: usize> OwnTable<T, N> {
    /// C's `VirtualAlloc(NULL, N * sizeof(T), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)`: zeroed; None when Windows
    /// refuses (C's NULL).
    pub fn allocate() -> Option<Self> {
        let bytes = size_of::<[T; N]>();
        // SAFETY: a fresh allocation of our own; VirtualAlloc reports failure as NULL.
        let p = unsafe {
            os::VirtualAlloc(
                core::ptr::null_mut(),
                bytes,
                os::MEM_RESERVE | os::MEM_COMMIT,
                os::PAGE_READWRITE,
            )
        };
        NonNull::new(p.cast::<[T; N]>()).map(Self)
    }

    /// The table's length (N).
    #[inline(always)]
    pub const fn len(self) -> usize {
        N
    }

    /// No records (N is 0).
    #[inline(always)]
    pub const fn is_empty(self) -> bool {
        N == 0
    }

    /// Record `i` (an index past N ends the process, where C would read past the table).
    #[inline(always)]
    pub fn at(self, i: usize) -> T {
        assert!(i < N);
        // SAFETY: an element of our own live table; plain data.
        unsafe { self.0.as_ptr().cast::<T>().add(i).read() }
    }

    /// Store record `i`.
    #[inline(always)]
    pub fn set_at(self, i: usize, value: T) {
        assert!(i < N);
        // SAFETY: as at.
        unsafe { self.0.as_ptr().cast::<T>().add(i).write(value) }
    }

    /// The whole table as a slice for `body` (one user at a time by the module's thread rule; never nested).
    pub fn with_mut<R>(self, body: impl FnOnce(&mut [T]) -> R) -> R {
        // SAFETY: our own live table; the module's thread rule makes this the only reference for the call.
        body(unsafe { &mut *self.0.as_ptr() })
    }

    /// The address C sees (`T *`).
    #[inline(always)]
    pub fn as_ptr(self) -> *mut T {
        self.0.as_ptr().cast()
    }

    /// C's `VirtualFree(table, 0, MEM_RELEASE)`: the table is gone (the caller drops every copy of the handle).
    pub fn release(self) -> bool {
        os::release(self.0.as_ptr().cast())
    }
}

// SAFETY: OwnTable is a transparent non-null pointer, so Option<OwnTable> is C's nullable `T *`.
unsafe impl<T: Plain, const N: usize> crate::c::SameLayout<*mut T> for Option<OwnTable<T, N>> {}

/// A table of `N` cell structs of ours in memory we allocate (C's VirtualAlloc'd ring whose rows C writes field by
/// field and publishes with an interlocked store): zeroed at allocation, which is a valid cell struct, and NULL until
/// then. The rows are only ever reached as cells, never copied whole.
#[repr(transparent)]
pub struct OwnCells<T: CellStruct, const N: usize>(NonNull<[T; N]>);

impl<T: CellStruct, const N: usize> Clone for OwnCells<T, N> {
    fn clone(&self) -> Self {
        *self
    }
}
impl<T: CellStruct, const N: usize> Copy for OwnCells<T, N> {}

// SAFETY: our own memory of cells, read and written cell by cell under the module's thread rule, as C's ring is.
unsafe impl<T: CellStruct, const N: usize> Sync for OwnCells<T, N> {}
// SAFETY: as above.
unsafe impl<T: CellStruct, const N: usize> Send for OwnCells<T, N> {}

impl<T: CellStruct, const N: usize> OwnCells<T, N> {
    /// C's `VirtualAlloc(NULL, N * sizeof(T), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)`: zeroed; None when Windows
    /// refuses (C's NULL).
    pub fn allocate() -> Option<Self> {
        let bytes = size_of::<[T; N]>();
        // SAFETY: a fresh allocation of our own; VirtualAlloc reports failure as NULL.
        let p = unsafe {
            os::VirtualAlloc(
                core::ptr::null_mut(),
                bytes,
                os::MEM_RESERVE | os::MEM_COMMIT,
                os::PAGE_READWRITE,
            )
        };
        NonNull::new(p.cast::<[T; N]>()).map(Self)
    }

    /// The table's length (N).
    #[inline(always)]
    pub const fn len(self) -> usize {
        N
    }

    /// No rows (N is 0).
    #[inline(always)]
    pub const fn is_empty(self) -> bool {
        N == 0
    }

    /// The rows, each reached through its cells (shared: cells need no exclusive reference).
    #[inline(always)]
    pub fn rows(&self) -> &[T] {
        // SAFETY: our own live table; zeroed memory is a valid cell struct and every write goes through cells.
        unsafe { &*self.0.as_ptr() }
    }

    /// The address C sees (`T *`).
    #[inline(always)]
    pub fn as_ptr(self) -> *mut T {
        self.0.as_ptr().cast()
    }

    /// C's `VirtualFree(table, 0, MEM_RELEASE)`: the table is gone (the caller drops every copy of the handle).
    pub fn release(self) -> bool {
        os::release(self.0.as_ptr().cast())
    }
}

// SAFETY: OwnCells is a transparent non-null pointer, so Option<OwnCells> is C's nullable `T *`.
unsafe impl<T: CellStruct, const N: usize> crate::c::SameLayout<*mut T> for Option<OwnCells<T, N>> {}

/// A table of our own records whose length is known only at run time (C's `VirtualAlloc(NULL, count * sizeof(T),
/// MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)` of world_hash's items, step_watch's system buffer): zeroed, NULL
/// until allocated. A State field `Cell<Option<RunTable<T>>>` is C's `T *`. The room is the allocation's own (its
/// committed pages, asked of Windows), so no length the module keeps can reach past it; the module keeps its
/// count as C does.
#[repr(transparent)]
pub struct RunTable<T: Plain>(NonNull<T>);

impl<T: Plain> Clone for RunTable<T> {
    fn clone(&self) -> Self {
        *self
    }
}
impl<T: Plain> Copy for RunTable<T> {}

// SAFETY: as OwnTable.
unsafe impl<T: Plain> Sync for RunTable<T> {}
// SAFETY: as above.
unsafe impl<T: Plain> Send for RunTable<T> {}

impl<T: Plain> RunTable<T> {
    /// C's `VirtualAlloc(NULL, count * sizeof(T), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)`: zeroed; None when
    /// Windows refuses or the size overflows (C's NULL).
    pub fn allocate(count: usize) -> Option<Self> {
        let bytes = count.checked_mul(size_of::<T>())?;
        os::alloc(bytes).and_then(|a| NonNull::new(a.value() as *mut T)).map(Self)
    }

    /// How many records the allocation holds (its committed pages / sizeof(T); at least the count allocated).
    pub fn room(self) -> usize {
        os::committed_bytes(crate::Address::new(self.0.as_ptr() as usize)) / size_of::<T>().max(1)
    }

    /// Record `i` (an index past the room ends the process, where C would read past the table).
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
        // SAFETY: our own live allocation of `room` records, zeroed or written as plain data.
        body(unsafe { core::slice::from_raw_parts(self.0.as_ptr(), room) })
    }

    /// The whole room as a mutable slice for `body` (as with).
    pub fn with_mut<R>(self, body: impl FnOnce(&mut [T]) -> R) -> R {
        let room = self.room();
        // SAFETY: as with; the module's thread rule makes this the only reference for the call.
        body(unsafe { core::slice::from_raw_parts_mut(self.0.as_ptr(), room) })
    }

    /// The address C sees (`T *`).
    pub fn as_ptr(self) -> *mut T {
        self.0.as_ptr()
    }

    /// C's `VirtualFree(table, 0, MEM_RELEASE)`: the table is gone (the caller drops every copy of the handle).
    pub fn release(self) -> bool {
        os::release(self.0.as_ptr().cast())
    }
}

// SAFETY: RunTable is a transparent non-null pointer, so Option<RunTable> is C's nullable `T *`.
unsafe impl<T: Plain> crate::c::SameLayout<*mut T> for Option<RunTable<T>> {}
