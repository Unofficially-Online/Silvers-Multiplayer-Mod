//! X4 record layouts and live virtual calls used by the suit. The image loaders stay with C's tables.
use x4::data::{component, component_filter_by_template, linear_velocity_controller, weapon};
use x4::{Address, guard, image};

use super::c_api;

/// The eject's aligned install description, with four inline entries and one macro.
#[repr(align(16))]
pub struct Description([u8; 0x60]);

impl Description {
    /// The vtable in pilot native's image, selected before each macro read.
    pub fn vtable() -> Address {
        image::address_in(c_api::native_base(), component_filter_by_template::global::VTABLE.rva)
    }

    /// Initialise only the three fields X4's installer needs.
    pub fn new(vtable: Address, item: Address) -> Self {
        let mut bytes = [0; 0x60];
        let at = component_filter_by_template::proposed::MACRO;
        bytes[..8].copy_from_slice(&vtable.value().to_ne_bytes());
        bytes[0x28..0x30].copy_from_slice(&4u64.to_ne_bytes());
        bytes[at..at + 8].copy_from_slice(&item.value().to_ne_bytes());
        Self(bytes)
    }

    /// The installer and the destructor get the same record.
    pub fn pointer(&mut self) -> *mut u8 {
        self.0.as_mut_ptr()
    }
}

/// The vector of macros for one group occupies three words.
pub const fn group_size() -> usize {
    24
}

/// The ware map grows in blocks of four entries.
pub const fn map_alignment() -> usize {
    0x40
}

/// X4's component iterator, filled by first and advanced by next.
#[repr(align(16))]
pub struct Walk([u8; 0x28]);

impl Walk {
    /// The iterator starts cleared.
    pub fn new() -> Self {
        Self([0; 0x28])
    }

    /// The list starts one word into the children record.
    pub fn first(&mut self, children: Address) {
        c_api::first_child(self.0.as_mut_ptr(), children.offset(8));
    }

    /// Move to the next child, including after an unreadable item.
    pub fn advance(&mut self) {
        c_api::next_child(self.0.as_mut_ptr());
    }

    /// A null bucket ends the walk.
    pub fn bucket(&self) -> Address {
        Address::new(usize::from_ne_bytes(self.0[..8].try_into().expect("bucket")))
    }

    /// Index into the current bucket.
    pub fn index(&self) -> usize {
        u32::from_ne_bytes(self.0[0x10..0x14].try_into().expect("index")) as usize
    }
}

/// Raise the execute fault caught by the eject's guard on a missing live entry.
fn null_call() {
    guard::raise_with(0xc000_0005, 0, &[8, 0]);
}

/// The eject checks the real class (slot 572), distinct from the zone ancestry query.
pub fn launcher(item: Address) -> bool {
    let Some(table) = item.read::<Address>().filter(|p| !p.is_null()) else {
        return false;
    };
    let entry = table.offset(component::slot::IS_REAL_CLASS.offset()).load_plain::<Address>();
    let Some(check) = entry.as_c_fn::<extern "C" fn(Address, u32) -> u8>() else {
        null_call();
        return false;
    };
    check(item, weapon::proposed::CLASS_BOMB_LAUNCHER) != 0
}

/// Allocation size for the linear velocity controller.
pub const fn motion_size() -> usize {
    linear_velocity_controller::proposed::SIZE as usize
}

/// The controller setter on the suit's vtable (slot 829).
pub fn setter(table: Address) -> Address {
    table.offset(component::proposed::slot::SET_MOVEMENT_CONTROLLER.offset()).load_plain()
}

/// X4 may have changed the setter since the check before the launch.
pub fn set_motion(table: Address, suit: Address, controller: Address) {
    let Some(set) = setter(table).as_c_fn::<extern "C" fn(Address, Address, u8, u8)>() else {
        null_call();
        return;
    };
    set(suit, controller, 1, 0);
}

/// An in-image movement vtable in the original build's numbering.
pub fn movement_rva(table: Address) -> Option<u32> {
    let base = image::base() as usize;
    if base == 0 || table.value() <= base {
        return None;
    }
    let rva = image::rva900_of(table);
    (rva < 0x0800_0000).then_some(rva as u32)
}

/// The cue event's first value after its header is the event object.
pub fn cue_object(event: Address) -> Address {
    event.offset(8)
}
