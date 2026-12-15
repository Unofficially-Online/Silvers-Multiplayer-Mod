//! The suit starts at the ship's exit. Track its controller and velocity for the first second.
use x4::data::{positional, zone};
use x4::guard::{Filter, catch};
use x4::{Address, CText, Row};

use super::types::PLAYER_SLOTS;
use super::x4_needs;
use super::{c_api, suit_state};

/// The transporter's push in metres per second.
pub const PUSH: f32 = 2.0;
/// The watch includes the last tick.
pub const WATCH_TICKS: u64 = 30;

/// Aligned output for X4's pose and velocity calls.
#[repr(align(16))]
struct Floats<const N: usize>([f32; N]);

/// Look for a zone among the first sixteen parents, outside the launch guard.
fn zone_of(object: Address) -> Option<Address> {
    let mut parent = object.component()?.parent()?;
    for _ in 0..16 {
        if parent.is_class_live(zone::CLASS_ZONE as i32) == Some(true) {
            return Some(parent.address());
        }
        parent = parent.parent()?;
    }
    None
}

/// The launch and watch both require a working time provider.
fn time() -> Option<f64> {
    let mut now = 0.0;
    (c_api::suit_time(&mut now) != 0).then_some(now)
}

/// Keep the first reason the start could not be given.
fn skip(why: CText) -> bool {
    suit_state::launch_skip(why);
    false
}

/// Give the suit X4's pose and controller. The setter runs even if the constructor returns null.
pub fn launch(_k: u32, suit: Address, ship: Address) -> bool {
    if !suit_state::launch_ready() {
        return skip(CText::of(c"functions"));
    }
    if suit.is_null() || ship.is_null() || suit == ship {
        return skip(CText::of(c"objects"));
    }
    let Some(zone) = zone_of(ship) else {
        return skip(CText::of(c"zone"));
    };
    let Some(now) = time() else {
        return skip(CText::of(c"time"));
    };
    let ready = |p: &Address| !p.is_null() && !x4_needs::setter(*p).is_null();
    let Some(table) = suit.read().filter(ready) else {
        return skip(CText::of(c"vtable"));
    };
    let mut pose = Floats([0.0; 16]);
    for i in [4, 9, 14] {
        pose.0[i] = 1.0;
    }
    let mut velocity = Floats([0.0; 8]);
    let result = catch(Filter::AccessViolation, || {
        suit_state::place_suit(ship, pose.0.as_mut_ptr(), velocity.0.as_mut_ptr(), PUSH, zone, now);
        let memory = suit_state::allocate_motion(x4_needs::motion_size(), 16);
        if memory.is_null() {
            return false;
        }
        let controller = suit_state::linear(memory, pose.0.as_ptr(), velocity.0.as_ptr(), now);
        x4_needs::set_motion(table, suit, controller);
        !controller.is_null()
    });
    match result {
        Err(_) => skip(CText::of(c"fault")),
        Ok(false) => skip(CText::of(c"allocate")),
        Ok(true) => {
            suit_state::launch_velocity_set([velocity.0[0], velocity.0[1], velocity.0[2]]);
            suit_state::launch_count();
            true
        }
    }
}

/// The initial movement sentinel forces a report even for a stationary suit.
pub fn start(k: u32, suit: Address, tick: u64) {
    if !(1..=PLAYER_SLOTS).contains(&k) {
        return;
    }
    if let Some(id) = suit.component().and_then(|object| object.runtime_id()) {
        suit_state::watch_set(k - 1, suit, id, tick.wrapping_add(WATCH_TICKS));
        suit_state::watch_initial(k - 1);
    }
}

/// The 64-byte temporary also bounds very large velocity text before the event buffer sees it.
fn event(write: impl FnOnce(&mut Row<'_>)) {
    let mut kind = [0; 64];
    let mut text = Row::begin(&mut kind);
    write(&mut text);
    text.finish();
    let room = c_api::events_room();
    let mut row = Row::begin_c(c_api::events_end(), room);
    if c_api::event_length() != 0 {
        row.append_text(",");
    }
    row.append_chars(&kind);
    if !row.is_empty() && row.fits() {
        c_api::event_length_add(row.len());
    }
}

/// Report a changed controller as absent, an image vtable RVA, or an outside address.
fn controller(k: u32, suit: Address) {
    let Some(movement) = suit.offset(positional::MOVEMENT_CONTROLLER).read::<Address>() else {
        return;
    };
    if movement == suit_state::watch(k - 1).movement {
        return;
    }
    suit_state::watch_changed(k - 1, movement);
    let table = if movement.is_null() { None } else { movement.read().and_then(x4_needs::movement_rva) };
    event(|row| {
        row.append_text("suitc:").append_uint(k).append_text("@");
        if movement.is_null() {
            row.append_text("0");
        } else if let Some(rva) = table {
            row.append_hex(rva);
        } else {
            row.append_text("h");
        }
    });
}

/// A missing zone, time or velocity sample leaves the controller event intact.
pub fn watch(k: u32, tick: u64) {
    if !(1..=PLAYER_SLOTS).contains(&k) {
        return;
    }
    let i = k - 1;
    let Some(suit) = suit_state::watch(i).suit.component() else {
        return;
    };
    if tick > suit_state::watch(i).until
        || suit.runtime_id().is_none_or(|id| id != suit_state::watch(i).id)
        || !suit_state::have_velocity()
    {
        suit_state::watch_clear(i);
        return;
    }
    controller(k, suit.address());
    let Some(zone) = zone_of(suit.address()) else {
        return;
    };
    let Some(now) = time() else {
        return;
    };
    let mut velocity = Floats([0.0; 8]);
    let sample = catch(Filter::AccessViolation, || {
        suit_state::read_velocity(suit.address(), velocity.0.as_mut_ptr(), now, zone);
    });
    if sample.is_ok() {
        event(|row| {
            row.append_text("suitv:").append_uint(k).append_text("@");
            row.append_fixed(f64::from(velocity.0[0]), 3);
            for value in &velocity.0[1..3] {
                row.append_text("/").append_fixed(f64::from(*value), 3);
            }
        });
    }
}
