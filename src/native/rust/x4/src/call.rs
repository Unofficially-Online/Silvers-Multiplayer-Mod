//! Calls into X4 at raw addresses with the Windows x64 C ABI (`extern "C"` is win64 on this target), and the
//! function types X4 calls back through.
//!
//! A typed function pointer is made here, once, from a fact (an RVA of a pinned function) or from an object's
//! vtable slot; module code then calls it as an ordinary `extern "C" fn` with no `unsafe`. The soundness of that rests
//! on the facts: the pin proved the bytes at the address are the function the type describes.
use core::ffi::{c_int, c_void};

use crate::facts::{Function, Slot};
use crate::generated::Component;
use crate::mem;

/// X4's ComputeAttention of an object (a virtual function): its attention level.
pub type ComputeAttention = extern "C" fn(*mut c_void) -> c_int;
/// U::Component::SetAttention(object, level).
pub type SetAttention = extern "C" fn(*mut c_void, c_int);
/// IsA(object, class id).
pub type IsA = extern "C" fn(*mut c_void, c_int) -> c_int;
/// The component registry's lookup: (map, runtime ID, 4) -> component or null.
pub type RegistryFind = extern "C" fn(*mut c_void, u64, u32) -> *mut c_void;

/// A pinned X4 function as a typed pointer.
///
/// `F` must be the `extern "C" fn` type of the function at `function` (the fact's signature).
#[inline]
pub fn function<F: Copy>(function: &Function) -> F {
    const { assert!(size_of::<F>() == size_of::<usize>()) };
    let address = function.address();
    // SAFETY: F is a function pointer type (size checked); the fact pins the function at this address.
    unsafe { core::mem::transmute_copy(&address) }
}

/// The entry of `slot` in the vtable of an object X4 itself just handed us (a hook's argument), read without the
/// guard as X4 reads it in the instruction we replaced.
#[inline]
pub fn vtable_entry_of_live<F: Copy>(object: *mut c_void, slot: Slot) -> F {
    const { assert!(size_of::<F>() == size_of::<usize>()) };
    // SAFETY: object is the live `this` of X4's own virtual call we stand in for; X4 itself loads this vtable
    // entry at the same moment, so the read is exactly as safe as X4's.
    unsafe {
        let vtable = *object.cast::<*const usize>();
        let entry = *vtable.add(slot.0 as usize);
        core::mem::transmute_copy(&entry)
    }
}

/// The entry of `slot` in the vtable of an object that may be gone: guarded reads; None when unreadable or null.
#[inline]
pub fn vtable_entry<F: Copy>(object: Component, slot: Slot) -> Option<F> {
    const { assert!(size_of::<F>() == size_of::<usize>()) };
    let vtable = mem::read::<*const u8>(object.ptr())?;
    if vtable.is_null() {
        return None;
    }
    let entry = mem::read::<usize>(vtable.wrapping_add(slot.offset()))?;
    if entry == 0 {
        return None;
    }
    // SAFETY: F is a function pointer type (size checked) and entry is non-null: X4's vtable entry for this slot.
    Some(unsafe { core::mem::transmute_copy(&entry) })
}

impl Component {
    /// X4's IsClass(class id) through the object's vtable; None when the object or its vtable is unreadable.
    #[inline]
    pub fn is_class(self, class_id: c_int) -> Option<bool> {
        let is_class = vtable_entry::<IsA>(self, crate::generated::component::slot::IS_CLASS)?;
        Some(is_class(self.ptr().cast(), class_id) != 0)
    }
}
