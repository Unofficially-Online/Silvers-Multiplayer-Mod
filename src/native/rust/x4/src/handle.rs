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
        pub struct $name(::core::ptr::NonNull<u8>);
        impl $name {
            /// The handle of an address; None for null.
            #[inline]
            pub fn from_ptr<T>(address: *const T) -> Option<Self> {
                ::core::ptr::NonNull::new(address.cast_mut().cast::<u8>()).map(Self)
            }
            /// The address (C's raw value).
            #[inline]
            pub fn ptr(self) -> *mut u8 {
                self.0.as_ptr()
            }
            /// The object's address as a value (a table key, a record's base: `x4::Address`).
            #[inline]
            pub fn address(self) -> $crate::Address {
                $crate::Address::new(self.0.as_ptr() as usize)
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

/// A `type=bool` field: the byte as stored, nonzero = true (C's x4_read_bool and its `value != 0`).
impl FieldValue for bool {
    #[inline]
    fn read_field(object: *const u8, field: Field<Self>) -> Option<Self> {
        mem::read_at::<u8>(object, field.offset).map(|byte| byte != 0)
    }
}

impl crate::generated::Component {
    /// The raw pointer C's prototypes use.
    #[inline]
    pub fn as_c(self) -> crate::Ptr {
        self.ptr().cast()
    }
}

/// An object's compute_attention (slot 703 of its vtable), as X4's virtual call reaches it: the attention level of
/// the object it is given (None: no object).
pub type AttentionRule = extern "C" fn(Option<crate::generated::Component>) -> core::ffi::c_int;

/// X4's SetAttention(object, level) (U::Component::SetAttention), the object passed on as given, NULL included (as
/// the C hook of ConnectTo forwards it).
#[inline]
pub fn set_attention(object: Option<crate::generated::Component>, level: core::ffi::c_int) {
    let set: extern "C" fn(Option<crate::generated::Component>, core::ffi::c_int) =
        crate::call::function(&crate::generated::component::function::SET_ATTENTION);
    set(object, level);
}

impl crate::generated::Component {
    /// X4's SetAttention(this object, level).
    #[inline]
    pub fn set_attention(self, level: core::ffi::c_int) {
        set_attention(Some(self), level);
    }

    /// The object's compute_attention (slot 703), read from the live object's vtable by plain loads as X4's own
    /// virtual call reads it; None when the entry is NULL. Only for an object X4 itself just handed us.
    #[inline]
    pub fn compute_attention_fn(self) -> Option<AttentionRule> {
        let slot = crate::generated::component::slot::COMPUTE_ATTENTION;
        // SAFETY: the object is the live `this` X4 handed to the hook that asks; X4 loads this vtable entry itself
        // in the instruction the hook replaced, so the plain loads are as safe as X4's.
        let entry = unsafe {
            let vtable = self.ptr().cast::<*const usize>().read_volatile();
            vtable.add(slot.0 as usize).read_volatile()
        };
        if entry == 0 {
            return None;
        }
        // SAFETY: a non-null entry of the object's vtable at this slot is X4's compute_attention (the slot fact).
        Some(unsafe { core::mem::transmute::<usize, AttentionRule>(entry) })
    }

    /// The 9.00 RVA of the object's vtable (guarded read); None when unreadable or outside X4's image.
    pub fn vtable_rva(self) -> Option<u32> {
        let vtable = crate::Address::of(self).read::<usize>()?;
        let pointer = vtable as *const u8;
        if !crate::image::contains(pointer) {
            return None;
        }
        Some(crate::image::r(pointer))
    }

    /// The container (ship or station) this entity occupies, read as U::GetPlayerOccupiedShip does: the first
    /// non-null entry of its occupied list that is also one of its ancestors (x4/player.h, guarded reads).
    pub fn occupied_container(self) -> Option<crate::generated::Component> {
        use crate::generated::{component, entity};
        let object = crate::Address::of(self);
        let begin = object.offset(entity::OCCUPIED_BEGIN.offset).read::<usize>()?;
        let end = object.offset(entity::OCCUPIED_END.offset).read::<usize>()?;
        if begin == 0 || end < begin {
            return None;
        }
        let mut entry = 0usize;
        let mut index = 0usize;
        while entry == 0 && index < OCCUPIED_SCAN && begin.wrapping_add(index * 8) < end {
            entry = crate::Address::new(begin.wrapping_add(index * 8)).read::<usize>()?;
            index += 1;
        }
        if entry == 0 {
            return None;
        }
        let mut ancestor = object.offset(component::PARENT.offset).read::<usize>()?;
        let mut depth = 0;
        while ancestor != 0 && depth < TREE_DEPTH_MAX {
            if ancestor == entry {
                return crate::Address::new(entry).component();
            }
            ancestor = crate::Address::new(ancestor).offset(component::PARENT.offset).read::<usize>()?;
            depth += 1;
        }
        None
    }
}

/// Entries of an occupied list looked at (ours: x4/player.h X4_PLAYER_OCCUPIED_SCAN).
const OCCUPIED_SCAN: usize = 64;
/// Parents followed up the universe tree (ours: x4/player.h X4_TREE_DEPTH_MAX).
const TREE_DEPTH_MAX: u32 = 17;

impl crate::generated::Universe {
    /// The live universe record (g_Universe, a plain load as X4's code reads it); None before the game has one.
    #[inline]
    pub fn live() -> Option<Self> {
        Self::from_ptr(crate::image::load_global(&crate::generated::universe::global::INSTANCE).as_c())
    }

    /// The local player object (guarded read); None when unreadable or none.
    #[inline]
    pub fn player(self) -> Option<crate::generated::Component> {
        self.get(crate::generated::universe::PLAYER).map(crate::generated::Component::from)
    }
}
