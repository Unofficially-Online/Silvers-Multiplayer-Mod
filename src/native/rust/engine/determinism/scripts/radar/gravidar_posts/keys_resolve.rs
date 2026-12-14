//! Keys and classes of contacts: a portable key when X4's object has one, else the runtime ID and the object's class.
use x4::c::Opaque;
use x4::{Address, Component, image, registry};

use super::c_api;
use super::state::{Item, KEY_NONE, NO_ITEM, STATE, count};

/// The object of a runtime ID through X4's registry (or the test's Find); None for 0 or an unknown ID.
fn object(runtime: u64) -> Option<Component> {
    if runtime == 0 {
        return None;
    }
    match STATE.find_override.get() {
        Some(find) => {
            let map = Opaque::of_value(registry::map()?.value());
            Address::new(find(map, runtime, registry::FIND_MODE_COMPONENT).value()).component()
        }
        None => registry::find(runtime),
    }
}

/// The object's class: the RVA of its vtable in X4's image; 0 when unreadable or outside it.
fn class(object: Option<Component>) -> u32 {
    let Some(object) = object else { return 0 };
    match object.address().read::<usize>() {
        Some(vtable)
            if vtable >= image::base() as usize && image::r(vtable as *const u8) < image::IMAGE_SPAN =>
        {
            image::r(vtable as *const u8)
        }
        _ => 0,
    }
}

/// The item of a runtime ID: its key (portable, or the runtime ID and class), as the digest uses it.
pub fn key(runtime: u64) -> Item {
    let mut klass = KEY_NONE;
    let key = c_api::world_key(runtime, &mut klass);
    let mut item = NO_ITEM;
    item.runtime = runtime;
    item.key = if key != 0 { key } else { runtime };
    item.klass = if key != 0 { klass } else { KEY_NONE };
    if key == 0 {
        count(&STATE.unmapped);
        item.class_rva = class(object(runtime));
    }
    item
}
