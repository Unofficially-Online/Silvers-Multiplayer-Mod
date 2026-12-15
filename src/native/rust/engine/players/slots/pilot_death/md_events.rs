//! Pin, build and post the slot player's deferred events and the immediate events shared with other cues.
use x4::c::flag;
use x4::data::{changed_object_event, event, event_source, memory, teleport_successful_event};
use x4::guard::{Filter, catch};
use x4::mem::{hash_ok_c, image_slice};
use x4::{Address, image};

use super::c_api;
use super::x4_needs::Pin;

/// Deferred posts need their two pins. Each further builder can disable the immediate path alone.
pub fn pins() {
    let on = !c_api::native_base().is_null() && c_api::build_pin() != 0 && c_api::deferred_pin() != 0;
    c_api::events_on_set(flag(on));
    c_api::events_more_set(flag(c_api::events_on() != 0 && c_api::immediate_pin() != 0));
    for builder in &BUILDERS {
        if c_api::events_more() == 0 {
            break;
        }
        let at = image::address_in(c_api::native_base(), builder.0);
        let holds = hash_ok_c(image_slice(at.as_c(), builder.1 as usize), builder.2.as_ptr());
        c_api::events_more_set(flag(holds));
    }
}

/// The builders of the events the immediate path posts, each pinned (C's pvehk_event_builders).
const BUILDERS: [Pin; 4] = [
    // control started
    Pin(0x70e033, 0x76, c"a14a1d34dc1275aed0164ad17a270f8e56dd2070ebaebed4b75a130d9c845ed6"),
    // control stopped
    Pin(0x70e4d5, 0x76, c"23b6a4808c652b33071e79b329e685aa4b2deac846ae2da4592fc07a77c01e3e"),
    // teleport successful
    Pin(0x7058e5, 0x59, c"291a315822eafec3fadbdf7260f766bca1244f2685bc5db797892c176d6b5fcf"),
    // ...its post
    Pin(0x705a64, 0x11, c"643b0d3d441e87bb62301aa2a2da4b06ceb7aafd3388ef24713bcc54635b850a"),
];

/// The first two payload words follow the common event header.
pub struct Event {
    /// The event's vtable RVA in X4's image.
    pub table: u32,
    /// The event record's size in bytes.
    pub size: u32,
    /// The first payload word.
    pub first: u64,
    /// The second payload word.
    pub second: u64,
}

impl Event {
    /// A standard change or control event.
    pub fn change(table: u32, first: u64, second: u64) -> Self {
        Self { table, size: changed_object_event::proposed::SIZE, first, second }
    }

    /// Allocate and clear X4's record. Deferred callers always supply room for both words.
    fn build(&self, immediate: Option<u8>) -> Option<Address> {
        let at = image::address_in(c_api::native_base(), memory::function::ALLOCATE.rva);
        let allocate: extern "C" fn(usize, usize, usize, usize, u32) -> Address =
            at.as_c_fn().expect("allocate event");
        let size = self.size as usize;
        let record = allocate(size, 0, 0, 0, 16);
        if record.is_null() {
            return None;
        }
        let table = image::address_in(c_api::native_base(), self.table);
        c_api::event_zero(record, size);
        record.store_plain(table);
        if immediate.is_none() || size >= event::FIRST_WORD + 8 {
            record.offset(event::FIRST_WORD).store_plain(self.first);
        }
        if immediate.is_none() || size >= event::SECOND_WORD + 8 {
            record.offset(event::SECOND_WORD).store_plain(self.second);
        }
        if let Some(flag) = immediate
            && self.size >= teleport_successful_event::proposed::SIZE
        {
            record.offset(teleport_successful_event::FLAG).store_plain(flag);
        }
        Some(record)
    }

    /// Count before the test callback or allocation. A fault here disables both paths.
    pub fn deferred(&self, player: Address, now: f64) {
        c_api::events_posted_add();
        if c_api::event_test() != 0 {
            c_api::event_record(player, self.table, self.first, self.second);
            return;
        }
        let result = catch(Filter::AccessViolation, || {
            if let Some(record) = self.build(None) {
                let rva = event_source::function::POST_EVENT_DEFERRED.rva;
                let at = image::address_in(c_api::native_base(), rva);
                let post: extern "C" fn(Address, Address, f64) = at.as_c_fn().expect("deferred event");
                post(player, record, now);
            }
        });
        if result.is_err() {
            c_api::events_on_set(0);
            c_api::events_more_set(0);
        }
    }

    /// Forward before the immediate post can free the event. Only close a scope opened for this call.
    pub fn immediate(&self, k: u32, flag: u8, now: f64) {
        let player = c_api::slot_player(k);
        if c_api::event_test() != 0 {
            c_api::events_posted_add();
            c_api::event_flag(flag);
            c_api::event_record(player, self.table, self.first, self.second);
            return;
        }
        let entered = c_api::scope_slot() != k && c_api::scope_enter(k) != 0;
        if c_api::scope_slot() != k {
            c_api::events_unscoped_add();
            return;
        }
        c_api::events_posted_add();
        let result = catch(Filter::AccessViolation, || {
            if let Some(record) = self.build(Some(flag)) {
                c_api::event_forward(k, record, now);
                let at = image::address_in(c_api::native_base(), event_source::function::POST_EVENT.rva);
                let post: extern "C" fn(Address, Address, f64, u8) = at.as_c_fn().expect("immediate event");
                post(player, record, now, 1);
            }
        });
        if result.is_err() {
            c_api::events_more_set(0);
        }
        if entered {
            c_api::scope_leave(k);
        }
    }
}
