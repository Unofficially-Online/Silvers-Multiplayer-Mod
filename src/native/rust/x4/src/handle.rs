//! X4 objects as value handles: `Component(NonNull<u8>)`, passed by value; `Option<Component>` is C's
//! `x4_component { uintptr_t raw; }` (0 = none). A handle is only an address: every read through it is guarded, so a
//! handle to an object X4 freed reads as None.
use crate::facts::Field;
use crate::mem::{self, Plain};

/// A value handle of an X4 class (`handle!(Zone, base = Component)`).
#[macro_export]
macro_rules! handle {
    ($(#[$doc:meta])* $name:ident) => {
        $(#[$doc])*
        #[repr(transparent)]
        #[derive(Clone, Copy, PartialEq, Eq, Debug)]
        pub struct $name(core::ptr::NonNull<u8>);
        impl $name {
            /// The handle of an address; None for null.
            #[inline]
            pub fn from_ptr<T>(address: *const T) -> Option<Self> {
                core::ptr::NonNull::new(address.cast_mut().cast::<u8>()).map(Self)
            }
            /// The address (C's raw value).
            #[inline]
            pub fn ptr(self) -> *mut u8 {
                self.0.as_ptr()
            }
            /// A field of this class, None when unreadable.
            #[inline]
            pub fn get<T: $crate::handle::FieldValue>(self, field: $crate::facts::Field<T>) -> Option<T> {
                T::read_field(self.0.as_ptr(), field)
            }
        }
        impl $crate::handle::FieldValue for $name {
            #[inline]
            fn read_field(object: *const u8, field: $crate::facts::Field<Self>) -> Option<Self> {
                $crate::handle::read_handle(object, field.offset).and_then(|p| Self::from_ptr(p))
            }
        }
    };
    ($(#[$doc:meta])* $name:ident, base = $base:ident) => {
        $crate::handle!($(#[$doc])* $name);
        impl From<$name> for $base {
            #[inline]
            fn from(handle: $name) -> $base {
                $base::from_ptr(handle.ptr()).unwrap()
            }
        }
    };
}

/// What a field can hold: plain values, or a handle (a pointer field naming a class).
pub trait FieldValue: Sized {
    /// The field at `object + field.offset`, None when unreadable (or a null handle).
    fn read_field(object: *const u8, field: Field<Self>) -> Option<Self>;
}

/// The address stored in a handle field (generated handles read their fields through this).
#[inline]
pub fn read_handle(object: *const u8, offset: usize) -> Option<*mut u8> {
    mem::read_at::<*mut u8>(object, offset)
}

impl<T: Plain> FieldValue for T {
    #[inline]
    fn read_field(object: *const u8, field: Field<Self>) -> Option<Self> {
        mem::read_at(object, field.offset)
    }
}

impl crate::generated::Component {
    /// The raw pointer C's prototypes use.
    #[inline]
    pub fn as_c(self) -> crate::Ptr {
        self.ptr().cast()
    }
}
