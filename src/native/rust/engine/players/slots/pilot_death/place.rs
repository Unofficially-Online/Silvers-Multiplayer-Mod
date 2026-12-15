//! Deliver a sector, zone or cluster change to each player missed by X4's own post.
use x4::c::flag;
use x4::data::{
    changed_cluster_event, changed_object_event, changed_sector_event, changed_zone_event, component, event,
    event_source, memory,
};
use x4::guard::{Filter, catch};
use x4::{Address, gate, image};

use super::types::PLAYER_SLOTS;
use super::{c_api, x4_needs};

/// Maximum carrier ancestry walked from a player's parent.
pub const UP: u32 = 16;
/// X4's changed-object event size.
const SIZE: usize = changed_object_event::proposed::SIZE as usize;

/// The caller owns this copy across the original post, which may destroy its argument.
#[repr(align(16))]
struct CopyEvent([u8; SIZE]);

impl CopyEvent {
    /// Pass the aligned copy to the forwarder for the duration of the call.
    fn address(&mut self) -> Address {
        Address::new(self.0.as_mut_ptr() as usize)
    }
}

/// The three place vtables in status order, or zero for a different event.
pub fn kind(event: Address) -> u32 {
    if event.is_null() {
        return 0;
    }
    let Some(table) = event.read::<Address>() else {
        return 0;
    };
    if table.is_null() || c_api::native_base().is_null() {
        return 0;
    }
    let tables = [
        changed_sector_event::global::VTABLE.rva,
        changed_zone_event::global::VTABLE.rva,
        changed_cluster_event::global::VTABLE.rva,
    ];
    for (i, rva) in tables.into_iter().enumerate() {
        if table == image::address_in(c_api::native_base(), rva) {
            return i as u32 + 1;
        }
    }
    0
}

/// Preserve the test callback's answer. The ordinary class test has a boolean result.
pub fn object(at: Address) -> i32 {
    if c_api::place_object_test() != 0 {
        return c_api::place_object(at);
    }
    if at.is_null() {
        return 0;
    }
    let Some(table) = at.read::<Address>().filter(|p| !p.is_null()) else {
        return 0;
    };
    flag(x4_needs::is_object(at, table))
}

/// Stop at the first object above the player.
pub fn carrier(player: Address) -> Option<Address> {
    if player.is_null() {
        return None;
    }
    let mut at = player.offset(component::PARENT.offset).read::<Address>()?;
    for _ in 0..UP {
        if at.is_null() {
            return None;
        }
        if object(at) != 0 {
            return Some(at);
        }
        at = at.offset(component::PARENT.offset).read()?;
    }
    None
}

/// Only a parent that will pass the leave check can open a new scope.
pub fn enter(k: u32) -> i32 {
    if c_api::scope_slot() != 0 {
        return 0;
    }
    let parent = c_api::slot_player(k).offset(component::PARENT.offset);
    if let Some(at) = parent.read::<Address>()
        && at == c_api::place_at(k)
    {
        return c_api::scope_enter(k);
    }
    0
}

/// Place mode selects the shared chain while the first player's listeners run.
pub fn forward(k: u32, event: Address, now: f64) {
    c_api::place_mode(1);
    c_api::place_forward(k, event, now);
    c_api::place_mode(0);
    c_api::place_forwarded_add();
}

/// The copy is useful only while the source slot's scope is current.
fn scoped(k: u32, event: Address, now: f64) {
    if c_api::scope_slot() == k {
        forward(k, event, now);
    } else {
        c_api::place_unscoped_add();
    }
}

/// Forward an event originally posted on the player, after the native post.
pub fn own(k: u32, event: Address, now: f64) {
    c_api::place_own_add();
    let entered = enter(k);
    scoped(k, event, now);
    if entered != 0 {
        c_api::scope_leave(k);
    }
}

/// Test records are freed here. X4 owns its allocation after the post.
fn allocate() -> Address {
    if c_api::place_tell_test() != 0 {
        return c_api::place_calloc();
    }
    let at = image::address_in(c_api::native_base(), memory::function::ALLOCATE.rva);
    let get: extern "C" fn(usize, usize, usize, usize, u32) -> Address =
        at.as_c_fn().expect("allocate event");
    get(SIZE, 0, 0, 0, 16)
}

/// Tell the player about the carrier's change and forward the private copy inside the same scope.
pub fn tell(k: u32, model: Address, now: f64) {
    let player = c_api::slot_player(k);
    let Some(table) = model.read::<Address>() else {
        return;
    };
    let Some(old) = model.offset(event::FIRST_WORD).read::<u64>() else {
        return;
    };
    let Some(new) = model.offset(event::SECOND_WORD).read::<u64>() else {
        return;
    };
    c_api::place_body_add();
    let entered = enter(k);
    let result = catch(Filter::AccessViolation, || {
        let record = allocate();
        if record.is_null() {
            return;
        }
        record.store_plain([0u8; SIZE]);
        record.store_plain(table);
        record.offset(event::FIRST_WORD).store_plain(old);
        record.offset(event::SECOND_WORD).store_plain(new);
        let mut copy = CopyEvent(record.load_plain());
        if c_api::place_tell_test() != 0 {
            c_api::place_tell(player, record);
            c_api::place_free(record);
        } else {
            let at = image::address_in(c_api::native_base(), event_source::function::POST_EVENT.rva);
            let post: extern "C" fn(Address, Address, f64, u8) = at.as_c_fn().expect("place change");
            post(player, record, now, 1);
        }
        scoped(k, copy.address(), now);
    });
    if result.is_err() {
        c_api::place_fault();
    }
    if entered != 0 {
        c_api::scope_leave(k);
    }
}

/// A player's own post takes priority over all carrier matches.
pub fn note(source: Address, event: Address, now: f64, copy: Address) -> u32 {
    if c_api::place_installed() == 0
        || c_api::forward_on() == 0
        || source.is_null()
        || c_api::first_player().is_null()
        || !gate::on_frame_thread()
        || kind(event) == 0
    {
        return 0;
    }
    c_api::place_seen_add();
    for k in 2..=PLAYER_SLOTS {
        if c_api::slot_player(k) == source {
            return if c_api::place_copy(event, copy) != 0 { k } else { 0 };
        }
    }
    for k in 2..=PLAYER_SLOTS {
        let player = c_api::slot_player(k);
        if !player.is_null()
            && (c_api::events_more() != 0 || c_api::place_tell_test() != 0)
            && carrier(player) == Some(source)
            && c_api::place_listed(player) == 0
        {
            tell(k, event, now);
        }
    }
    0
}

/// Recognise X4's unscoped post on the first player independently of the carrier check.
pub fn first(source: Address, event: Address) -> bool {
    if c_api::place_installed() == 0
        || c_api::forward_on() == 0
        || source.is_null()
        || source != c_api::first_player()
        || c_api::scope_slot() != 0
        || !gate::on_frame_thread()
        || kind(event) == 0
    {
        return false;
    }
    c_api::place1_posts_add();
    true
}

/// Bracket only the native post with the first player's depth, then deliver the saved copy.
pub fn post(source: Address, event: Address, time: f64, immediate: u8) -> usize {
    let mut copy = CopyEvent([0; SIZE]);
    let k = note(source, event, time, copy.address());
    let own_first = first(source, event);
    if own_first {
        c_api::place_open_add();
    }
    let send: extern "C" fn(Address, Address, f64, u8) -> usize =
        c_api::place_post_test().as_c_fn().unwrap_or_else(|| {
            let at = image::address_in(c_api::native_base(), event_source::function::POST_EVENT.rva);
            at.as_c_fn().expect("place post")
        });
    let answer = send(source, event, time, immediate);
    if own_first && c_api::place_open() != 0 {
        c_api::place_open_sub();
    }
    if k != 0 {
        own(k, copy.address(), time);
    }
    answer
}
