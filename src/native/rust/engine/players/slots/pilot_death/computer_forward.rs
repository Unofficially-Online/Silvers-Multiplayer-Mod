//! Forward a seated player's ship computer signals to the shared cues on the first player's computer.
use core::ffi::c_char;

use x4::c::Opaque;
use x4::data::{component, event_source, player, sound};
use x4::guard::{Filter, catch};
use x4::{Address, CText, Row, gate, image};

use super::types::PLAYER_SLOTS;
use super::{c_api, computer_sites, hazard_sound};

/// X4's hazard sound call, including the signed short between the floats and the double.
pub type Sound = extern "C" fn(
    Opaque,
    Opaque,
    Opaque,
    Opaque,
    Opaque,
    Opaque,
    i32,
    f32,
    f32,
    i16,
    f64,
    i32,
    Opaque,
    Opaque,
) -> usize;

/// Select the moving player's emitter, suppressing only the audio on another client.
pub fn emitter(original: Opaque) -> Option<Opaque> {
    let moving = c_api::moving_player();
    let mut owner = 0;
    if !moving.is_null() {
        owner = u32::from(moving == c_api::first_player());
        if let Some(k) = (2..=PLAYER_SLOTS).find(|&k| c_api::slot_player(k) == moving) {
            owner = k;
        }
    }
    if !hazard_sound::local(owner, c_api::session_slot(), gate::active()) {
        c_api::clicks_dropped_add();
        return None;
    }
    if owner != 0 {
        c_api::clicks_played_add();
    }
    if owner > 1 {
        c_api::click_moved();
        Some(Opaque::of_value(moving.offset(component::SOUND_EMITTER).value()))
    } else {
        c_api::click_kept();
        Some(original)
    }
}

/// Select the test sound or X4's entry only after counting the click.
pub fn sound() -> Sound {
    c_api::sound_test().as_c_fn().unwrap_or_else(|| {
        let entry = image::address_in(c_api::native_base(), sound::proposed::function::START_14E94F0.rva);
        entry.as_c_fn().expect("hazard sound")
    })
}

/// The player's computer is the out parameter of X4's speaker lookup.
pub fn computer(player: Address) -> Address {
    if player.is_null() || c_api::computer_on() == 0 {
        return Address::NULL;
    }
    catch(Filter::AccessViolation, || {
        let lookup: extern "C" fn(Address, *mut Address) -> Address =
            c_api::speaker_test().as_c_fn().unwrap_or_else(|| {
                let rva = player::proposed::function::FIND_SPEAKER.rva;
                let entry = image::address_in(c_api::native_base(), rva);
                entry.as_c_fn().expect("computer lookup")
            });
        let mut entity = Address::NULL;
        lookup(player, &mut entity);
        entity
    })
    .unwrap_or(Address::NULL)
}

/// Match the source by pointer among the seated players after the first.
pub fn slot(source: Address) -> u32 {
    if source.is_null() {
        return 0;
    }
    for k in 2..=PLAYER_SLOTS {
        if c_api::seated(k) != 0
            && !c_api::slot_player(k).is_null()
            && computer(c_api::slot_player(k)) == source
        {
            return k;
        }
    }
    0
}

/// Mission ownership also recognises the first player's computer by runtime ID.
pub fn slot_by_id(id: u64) -> u32 {
    if c_api::computer_installed() == 0 || id == 0 {
        return 0;
    }
    for k in 1..=PLAYER_SLOTS {
        let player = if k == 1 { c_api::first_player() } else { c_api::slot_player(k) };
        if player.is_null() || (k >= 2 && c_api::seated(k) == 0) {
            continue;
        }
        if computer(player).component().and_then(|object| object.runtime_id()) == Some(id) {
            return k;
        }
    }
    0
}

/// Enter the source slot only when necessary and verify the effective scope after the attempt.
pub fn note(source: Address, event: Address, now: f64) {
    if c_api::computer_installed() == 0
        || c_api::forward_on() == 0
        || source.is_null()
        || event.is_null()
        || !gate::on_frame_thread()
    {
        return;
    }
    c_api::computer_seen_add();
    let k = slot(source);
    if k == 0 {
        return;
    }
    let first = computer(c_api::first_player());
    if first.is_null() || first == source {
        return;
    }
    let entered = c_api::scope_slot() != k && c_api::scope_enter(k) != 0;
    if c_api::scope_slot() != k {
        c_api::computer_unscoped_add();
        return;
    }
    c_api::computer_forwarded_add();
    c_api::forward_computer(k, first, event, now);
    if entered {
        c_api::scope_leave(k);
    }
}

/// The original post always follows the note and receives its original arguments.
pub fn post(source: Address, event: Address, time: f64, immediate: u8) -> usize {
    note(source, event, time);
    let send: extern "C" fn(Address, Address, f64, u8) -> usize =
        c_api::post_test().as_c_fn().unwrap_or_else(|| {
            let entry = image::address_in(c_api::native_base(), event_source::function::POST_EVENT.rva);
            entry.as_c_fn().expect("computer post")
        });
    send(source, event, time, immediate)
}

/// The first part must fit before the diagnostic reads the input state.
pub fn status(out: *mut c_char, capacity: usize) -> i32 {
    let mut row = Row::begin_c(out, capacity);
    row.append_text(" computer=").append_int(c_api::computer_on());
    row.append_text("/").append_int(c_api::computer_installed());
    row.append_text("/").append_i64(c_api::computer_seen());
    row.append_text("/").append_i64(c_api::computer_forwarded());
    row.append_text("/").append_i64(c_api::computer_unscoped());
    row.append_text("/").append_int(c_api::hazard_installed());
    row.append_int(c_api::atmosphere_installed()).append_int(c_api::click_installed());
    row.append_text("/").append_i64(c_api::clicks_moved());
    row.append_text("/").append_i64(c_api::clicks_kept());
    row.append_text(" bar=").append_int(c_api::bar_installed());
    row.append_text("/").append_i64(c_api::bar_shown());
    row.append_text("/").append_i64(c_api::bar_hidden());
    row.append_text("/").append_i64(c_api::bar_kept());
    if !row.fits() {
        return 0;
    }
    let mut input = [0u8; 40];
    if c_api::input_text(input.as_mut_ptr().cast(), input.len()) == 0 {
        input[..2].copy_from_slice(b"-\0");
    }
    row.append_text(" hold=").append_int(c_api::hold_installed());
    row.append_text("/").append_i64(c_api::hold_own());
    row.append_text("/").append_i64(c_api::hold_kept());
    row.append_text("/").append_i64(c_api::hold_steer());
    row.append_text(" handover=").append_int(c_api::handover_on());
    row.append_text("/").append_i64(c_api::handovers());
    row.append_text(" input=").append_chars(&input);
    row.append_text(" click_owner=").append_i64(c_api::clicks_played());
    row.append_text("/").append_i64(c_api::clicks_dropped());
    row.end()
}

/// The gate needs the sound check while any of its four owners has sites installed.
pub fn installed() -> bool {
    c_api::sound_installed() != 0
        || c_api::source_installed() != 0
        || c_api::computer_installed() != 0
        || c_api::open_installed() != 0
}

/// Stop at the first lost site and retain the reason from the first failed tick.
pub fn check() -> bool {
    let why = if c_api::sound_intact() == 0 {
        c"sound_entry_lost"
    } else if c_api::source_intact() == 0 {
        c"source_entry_lost"
    } else if !computer_sites::intact() {
        c"computer_site_lost"
    } else if c_api::open_intact() == 0 {
        c"open_slot_lost"
    } else {
        return true;
    };
    if c_api::sound_why().is(c"-") {
        c_api::sound_why_set(CText::of(why));
    }
    false
}
