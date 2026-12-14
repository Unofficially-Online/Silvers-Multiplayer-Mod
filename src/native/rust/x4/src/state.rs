//! The pieces of a module's state that C code may also read and write while the module's C twin exists: a C int
//! used as a flag, named modes over a C integer, a C string pointer, a fixed list with C's layout.
//!
//! Every type here accepts any value C may store (a Rust `enum` or `bool` would not), and is read and written only
//! by plain loads and stores (`x4::Cell`), never through a reference into it.
use core::ffi::{CStr, c_char};

use crate::global::Cell;

/// A C `int` that C stores and tests as a yes/no flag (`if (armed)`); any non-zero value is "set".
#[repr(transparent)]
pub struct Flag(Cell<i32>);

impl Flag {
    /// A flag's initial value.
    pub const fn new(on: bool) -> Self {
        Self(Cell::new(on as i32))
    }

    /// C's `if (flag)`.
    #[inline(always)]
    pub fn is_set(&self) -> bool {
        self.0.get() != 0
    }

    /// C's `flag = on ? 1 : 0`.
    #[inline(always)]
    pub fn set(&self, on: bool) {
        self.0.set(on as i32);
    }

    /// The stored integer (C code may store values other than 1).
    #[inline(always)]
    pub fn raw(&self) -> i32 {
        self.0.get()
    }

    /// Store an integer as C does (`flag = 2`).
    #[inline(always)]
    pub fn set_raw(&self, value: i32) {
        self.0.set(value);
    }

    /// The address C sees (`int *`).
    #[inline(always)]
    pub fn as_ptr(&self) -> *mut i32 {
        self.0.as_ptr()
    }
}

/// Named values over a C integer: a mode, a kind, a stop reason. C may store any integer, so this is a newtype
/// with named constants, not a Rust `enum`:
/// ```ignore
/// x4::c_enum! {
///     /// What the module does with attention.
///     pub Mode: i32 { OFF = 0, PLAYERS = 1, OBSERVE = 2 }
/// }
/// if STATE.mode.get() == Mode::PLAYERS { ... }
/// ```
#[macro_export]
macro_rules! c_enum {
    (
        $(#[$doc:meta])*
        $vis:vis $name:ident : $repr:ty { $( $(#[$value_doc:meta])* $value:ident = $number:expr ),* $(,)? }
    ) => {
        $(#[$doc])*
        #[repr(transparent)]
        #[derive(Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Debug, Default)]
        $vis struct $name(pub $repr);

        // SAFETY: a transparent wrapper of its C integer, so C's state of that integer type is this enum.
        unsafe impl $crate::c::SameLayout<$repr> for $name {}

        #[allow(dead_code)]
        impl $name {
            $( $(#[$value_doc])* pub const $value: Self = Self($number); )*

            /// The C integer.
            #[inline(always)]
            pub const fn value(self) -> $repr {
                self.0
            }
        }

        impl ::core::convert::From<$repr> for $name {
            #[inline(always)]
            fn from(value: $repr) -> Self {
                Self(value)
            }
        }

        impl ::core::convert::From<$name> for $repr {
            #[inline(always)]
            fn from(value: $name) -> $repr {
                value.0
            }
        }
    };
}

/// A C string pointer (`const char *`) as C code keeps it in state: a literal (`stage = "armed"`), or null.
/// Thin and C-compatible, unlike `&'static CStr`.
#[repr(transparent)]
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct CText(*const c_char);

// SAFETY: a pointer to an immutable NUL-terminated string (a literal of C or Rust), shared as C shares it.
unsafe impl Sync for CText {}
// SAFETY: as above.
unsafe impl Send for CText {}

impl CText {
    /// C's NULL.
    pub const NULL: Self = Self(core::ptr::null());

    /// A Rust literal: `CText::of(c"armed")`.
    #[inline(always)]
    pub const fn of(text: &'static CStr) -> Self {
        Self(text.as_ptr())
    }

    /// The pointer C handed over (c_api.rs, the Lua runtime).
    #[inline(always)]
    pub const fn from_c(pointer: *const c_char) -> Self {
        Self(pointer)
    }

    /// The pointer C sees.
    #[inline(always)]
    pub const fn as_ptr(self) -> *const c_char {
        self.0
    }

    /// C's `text == NULL`.
    #[inline(always)]
    pub fn is_null(self) -> bool {
        self.0.is_null()
    }

    /// The bytes before the NUL; None for NULL.
    pub fn bytes(self) -> Option<&'static [u8]> {
        if self.0.is_null() {
            return None;
        }
        // SAFETY: a CText holds NULL or a NUL-terminated string that lives as long as the module (a literal, or a
        // string C keeps in static storage), as the C code that stores it requires.
        Some(unsafe { CStr::from_ptr(self.0) }.to_bytes())
    }

    /// C's `!strcmp(text, other)`. NULL is equal to nothing (C would fault: keep C's own null checks before).
    pub fn is(self, other: &CStr) -> bool {
        self.bytes() == Some(other.to_bytes())
    }
}

impl Default for CText {
    fn default() -> Self {
        Self::NULL
    }
}

/// A list of at most `N` values with C's layout: the array, then the count (C's `T items[N]; unsigned count;`).
/// Read and written by plain loads and stores, like `Cell`.
#[repr(C)]
pub struct FixedList<T: Copy, const N: usize> {
    /// The values; only the first `len` count.
    pub items: Cell<[T; N]>,
    /// How many values count.
    pub len: Cell<u32>,
}

impl<T: Copy, const N: usize> FixedList<T, N> {
    /// An empty list whose unused places hold `empty`.
    pub const fn new(empty: T) -> Self {
        Self { items: Cell::new([empty; N]), len: Cell::new(0) }
    }

    /// The count (never more than N).
    #[inline]
    pub fn len(&self) -> usize {
        (self.len.get() as usize).min(N)
    }

    /// No values.
    #[inline]
    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    /// Value `i`; None past the count.
    #[inline]
    pub fn get(&self, i: usize) -> Option<T> {
        if i < self.len() { Some(self.items.at(i)) } else { None }
    }

    /// Append; false (and nothing changes) when full.
    #[inline]
    pub fn push(&self, value: T) -> bool {
        let n = self.len();
        if n >= N {
            return false;
        }
        self.items.set_at(n, value);
        self.len.set(n as u32 + 1);
        true
    }

    /// The count to 0 (the values stay, as C's `count = 0`).
    #[inline]
    pub fn clear(&self) {
        self.len.set(0);
    }

    /// The counted values, in order (copies).
    pub fn iter(&self) -> impl Iterator<Item = T> + '_ {
        (0..self.len()).map(move |i| self.items.at(i))
    }
}
