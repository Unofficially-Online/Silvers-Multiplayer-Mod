//! Attribute ship notices to seated players, preserving X4's post or constructor result.
use core::ffi::c_char;

use x4::c::Opaque;
use x4::data::{destructible_repaired_event, event, event_source};
use x4::{Address, Row, image};

use super::c_api;
use super::types::PLAYER_SLOTS;

/// C's notice table starts with kills and repaired leaks and ends with the repair constructor.
pub const KILL: u32 = 0;
/// A hull leak.
pub const LEAK: u32 = 1;
/// A collected power-up.
pub const POWERUP: u32 = 2;
/// Collected ammunition.
pub const AMMO: u32 = 3;
/// A defused bomb.
pub const DEFUSED: u32 = 4;
/// A repaired leak, reported through the repair constructor's site.
pub const REPAIRED: u32 = 5;
/// The number of notice sites.
pub const SITES: u32 = 6;

/// Use the first matching seated player. Test posts bypass the simulation clock.
pub fn tell(which: u32, actor: Address, first: u64, second: u64) -> u32 {
    if which >= SITES || actor.is_null() || (c_api::events_more() == 0 && c_api::notice_test() == 0) {
        return 0;
    }
    for k in 2..=PLAYER_SLOTS {
        if c_api::seated(k) == 0 || c_api::slot_player(k).is_null() || c_api::notice_ship(k) != actor {
            continue;
        }
        let mut now = 0.0;
        if c_api::notice_test() == 0 && c_api::suit_time(&mut now) == 0 {
            return 0;
        }
        c_api::notice_told_add(which);
        let table = c_api::notice_table(which);
        let size = c_api::notice_size(which);
        c_api::notice_now(k, table, size, first, second, now);
        return k;
    }
    0
}

/// Kills carry the method before the victim's ID.
pub fn killed(actor: Address, victim: u64, method: u32) -> u32 {
    if victim == 0 { 0 } else { tell(KILL, actor, u64::from(method), victim) }
}

/// The leak ID is required, its parent may be absent.
pub fn leak(actor: Address, leak: u64, parent: u64) -> u32 {
    if leak == 0 { 0 } else { tell(LEAK, actor, leak, parent) }
}

/// Read only the payload words present in this notice. Keep the first if reading the second fails.
pub fn read(record: Address, first: &mut u64, second: &mut u64) -> u32 {
    *first = 0;
    *second = 0;
    if record.is_null() {
        return SITES;
    }
    let Some(table) = record.read::<Address>() else {
        return SITES;
    };
    for i in 0..SITES {
        if table != image::address_in(c_api::native_base(), c_api::notice_table(i)) {
            continue;
        }
        if c_api::notice_size(i) as usize >= event::FIRST_WORD + 8 {
            let Some(value) = record.offset(event::FIRST_WORD).read() else {
                return SITES;
            };
            *first = value;
        }
        if c_api::notice_size(i) as usize >= event::SECOND_WORD + 8 {
            let Some(value) = record.offset(event::SECOND_WORD).read() else {
                return SITES;
            };
            *second = value;
        }
        return i;
    }
    SITES
}

/// Save the payload before X4 can free it. Notify the player only after the original call.
pub fn post(actor: Address, event: Address, time: f64, immediate: u8) -> usize {
    let (mut first, mut second) = (0, 0);
    let which = if !actor.is_null() && c_api::scope_slot() == 0 {
        read(event, &mut first, &mut second)
    } else {
        SITES
    };
    let at = image::address_in(c_api::native_base(), event_source::function::POST_EVENT.rva);
    let send: extern "C" fn(Address, Address, f64, u8) -> usize = at.as_c_fn().expect("notice post");
    let answer = send(actor, event, time, immediate);
    if which < SITES {
        c_api::notice_seen_add(which);
        match which {
            KILL => killed(actor, second, first as u32),
            LEAK => leak(actor, first, second),
            _ => tell(which, actor, first, second),
        };
    }
    answer
}

/// Count every repair constructor, even when no player can receive the result.
pub fn construct(event: Address, repaired: Opaque, other: Opaque, actor: Address) -> Opaque {
    let rva = destructible_repaired_event::proposed::rva::CONSTRUCT;
    let at = image::address_in(c_api::native_base(), rva);
    let make: extern "C" fn(Address, Opaque, Opaque) -> Opaque = at.as_c_fn().expect("repair constructor");
    let made = make(event, repaired, other);
    let (mut first, mut second) = (0, 0);
    c_api::notice_seen_add(REPAIRED);
    if !actor.is_null()
        && c_api::scope_slot() == 0
        && read(event, &mut first, &mut second) == REPAIRED
        && first != 0
    {
        tell(REPAIRED, actor, first, second);
    }
    made
}

/// Each iteration counts its entire snprintf fragment, including a truncated last number.
pub fn seen(out: *mut c_char, capacity: usize) -> i32 {
    let mut row = Row::begin_c(out, capacity);
    for i in 0..SITES {
        if !row.fits() {
            break;
        }
        if i != 0 {
            row.append_text(":");
        }
        row.append_i64(c_api::notice_seen(i));
    }
    row.length()
}

/// Count each active site once regardless of flag magnitude.
pub fn installed() -> i32 {
    (0..SITES).filter(|&i| c_api::notice_installed(i) != 0).count() as i32
}

/// Total the signed per-site counters in table order.
pub fn told() -> i64 {
    (0..SITES).fold(0i64, |n, i| n.wrapping_add(c_api::notice_told(i)))
}
