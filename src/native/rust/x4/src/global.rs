//! Module state: C's file-level statics, with C's layout and C's rules, and no `unsafe` at the use.
//!
//! The gate's modules keep their state in plain statics that X4's threads touch under the module's own rule (the
//! frame thread only, or under the module's lock); a value another thread reads without the lock is a counter or a
//! flag whose torn or stale read the C code already accepts. `Global<T>` is exactly that: a `T` at a fixed address
//! (its first and only field at offset 0, so C declares it `extern T name;` and reads and writes the same bytes), loads and
//! stores that compile to the same plain `mov` as C's, and no lock that would change timing. Where C used
//! Interlocked* the Rust state is an atomic of the same size (`AtomicI32` for `volatile LONG`, `AtomicI64` for
//! `volatile LONG64`): the same `lock xadd` / `xchg` / plain `mov` on x86-64.
//! Each module states, per global, which thread or lock owns it; `Global` cannot check that, as C cannot.
use core::cell::UnsafeCell;

/// A module-level static shared with C under the module's own thread rule.
///
/// 16-byte aligned: clang assumes a C global array of 16 bytes or more is 16-aligned and clears or copies one with
/// `movaps` (found by the gate tests: an 8-aligned Rust array faulted in a C memset); scalars over-aligned are
/// harmless to C.
#[repr(C, align(16))]
pub struct Global<T>(UnsafeCell<T>);

/// A static shared with C at offset zero, 16-byte aligned for the same reason as `Global`.
/// Read-only tables wrap their values directly. Writable hubs wrap cells or atomics.
#[repr(C, align(16))]
pub struct Table<T>(pub T);

/// A field of a module's state struct (`STATE.counts.calls`): C's layout and the field's own alignment, plain loads
/// and stores (`get`, `set`, `bump`), never a reference into it, so it stays sound when X4 re-enters the module and
/// when another thread reads it without the lock, as C allows. The struct itself is `#[repr(C, align(16))]` (the
/// rule of `Global`); C code reaches a field through the module's `c_api.rs`.
#[repr(transparent)]
pub struct Cell<T>(UnsafeCell<T>);

/// The pilot's name of `Cell` (determinism/attention/view_points until JOB C).
pub type Member<T> = Cell<T>;

impl<T> core::ops::Deref for Table<T> {
    type Target = T;
    fn deref(&self) -> &T {
        &self.0
    }
}

// SAFETY: the module's documented owner rule (one thread, or the module's lock) serializes writers, as in the C it
// mirrors; readers on other threads read counters and flags whose stale value the module tolerates.
unsafe impl<T> Sync for Global<T> {}
// SAFETY: as Global: the module's owner rule for the struct holds for each of its fields.
unsafe impl<T> Sync for Cell<T> {}

/// Integer counters: C's `++x` (wrapping, not atomic).
pub trait Count: Copy {
    /// `x + 1`, wrapping.
    fn plus_one(self) -> Self;
    /// `x - 1`, wrapping.
    fn minus_one(self) -> Self;
}

macro_rules! count {
    ($($t:ty),*) => {$(impl Count for $t {
        #[inline(always)]
        fn plus_one(self) -> Self { self.wrapping_add(1) }
        #[inline(always)]
        fn minus_one(self) -> Self { self.wrapping_sub(1) }
    })*};
}
count!(u8, u32, u64, i32, i64, usize);

macro_rules! cell_api {
    ($cell:ident) => {
        impl<T: Copy> $cell<T> {
            /// A static's initial value.
            pub const fn new(value: T) -> Self {
                Self(UnsafeCell::new(value))
            }

            /// The value now (a plain load).
            #[inline(always)]
            pub fn get(&self) -> T {
                // SAFETY: a plain load of a Copy value at a fixed address; see the Sync rule above.
                unsafe { *self.0.get() }
            }

            /// Store a value (a plain store).
            #[inline(always)]
            pub fn set(&self, value: T) {
                // SAFETY: a plain store; see the Sync rule above.
                unsafe { *self.0.get() = value }
            }

            /// The address C sees.
            #[inline(always)]
            pub fn as_ptr(&self) -> *mut T {
                self.0.get()
            }
        }

        impl<T: Count> $cell<T> {
            /// C's `++x` on a plain static.
            #[inline(always)]
            pub fn bump(&self) {
                self.set(self.get().plus_one());
            }

            /// C's `--x` on a plain static.
            #[inline(always)]
            pub fn drop_one(&self) {
                self.set(self.get().minus_one());
            }
        }

        impl<T: Copy, const N: usize> $cell<[T; N]> {
            /// Element `i` (C indexes without a check; an index past the end stops the process here).
            #[inline(always)]
            pub fn at(&self, i: usize) -> T {
                // SAFETY: an element load inside the array (the index is checked); see the Sync rule above.
                unsafe { (*self.0.get())[i] }
            }

            /// Store element `i`.
            #[inline(always)]
            pub fn set_at(&self, i: usize, value: T) {
                // SAFETY: an element store inside the array (the index is checked); see the Sync rule above.
                unsafe { (*self.0.get())[i] = value }
            }

            /// The whole array (C's memcpy out).
            #[inline(always)]
            pub fn load(&self) -> [T; N] {
                self.get()
            }

            /// The whole array (C's memcpy in).
            #[inline(always)]
            pub fn store(&self, value: [T; N]) {
                self.set(value)
            }

            /// Every element the same (C's memset to 0 for 0), in place: large tables never pass through the stack.
            #[inline]
            pub fn fill(&self, value: T) {
                let base = self.0.get().cast::<T>();
                for i in 0..N {
                    // SAFETY: element i of the array, i < N; see the Sync rule above.
                    unsafe { base.add(i).write(value) }
                }
            }
        }

        impl<T: Copy, const N: usize, const M: usize> $cell<[[T; N]; M]> {
            /// Element `[i][j]` of a two-dimensional table (C's `table[i][j]`), without copying a row.
            #[inline(always)]
            pub fn at2(&self, i: usize, j: usize) -> T {
                // SAFETY: an element load inside the table (both indexes are checked); see the Sync rule above.
                unsafe { (*self.0.get())[i][j] }
            }

            /// Store element `[i][j]`.
            #[inline(always)]
            pub fn set_at2(&self, i: usize, j: usize, value: T) {
                // SAFETY: an element store inside the table (both indexes are checked); see the Sync rule above.
                unsafe { (*self.0.get())[i][j] = value }
            }
        }

        impl<T: Copy, const N: usize> $cell<[T; N]> {
            /// The whole array as a slice for `body` (C's static work buffer, one user at a time by the module's
            /// thread rule: never call it again from inside `body`).
            #[inline]
            pub fn with_mut<R>(&self, body: impl FnOnce(&mut [T]) -> R) -> R {
                // SAFETY: the module's thread rule makes this the only live reference for the call (as C's single
                // static buffer); the borrow ends with `body`.
                body(unsafe { &mut *self.0.get() })
            }
        }

        impl<T: Count, const N: usize> $cell<[T; N]> {
            /// C's `++x[i]`.
            #[inline(always)]
            pub fn bump_at(&self, i: usize) {
                self.set_at(i, self.at(i).plus_one());
            }
        }

        impl<const N: usize> $cell<[u8; N]> {
            /// The bytes as a slice: a buffer the module's thread rule gives to one user at a time (C's function-level
            /// static buffer, kept at a fixed address).
            #[allow(clippy::mut_from_ref)]
            pub fn bytes_mut(&self) -> &mut [u8] {
                // SAFETY: the module's thread rule makes this the only live reference (as C's single static buffer).
                unsafe { &mut *self.0.get() }
            }
        }
    };
}
cell_api!(Global);
cell_api!(Cell);
