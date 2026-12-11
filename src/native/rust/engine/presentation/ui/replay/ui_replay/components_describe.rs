//! A component the other clients cannot name: every refusal of a component argument says why after the reason
//! (null | no_runtime_id/class=.../macro=... | gone/id=... | no_portable/id=.../class=.../macro=.../sector=...).
//! AutopilotStart to a component with no portable identity is sent as its sector and the place in the sector's
//! frame: the form X4's own course to a place in empty space takes (C's ui_replay/calls.h).
use x4::data::{component, r#macro};
use x4::guard::{self, Filter};
use x4::{Address, CText, Ordering, Row};

use super::state::STATE;
use super::types::{ARGS, CLASS_TEXT, MACRO_TEXT, SHORT_STRING, VECTOR};
use super::{c_api, refs_encode, targets_stub};

/// The macro's name string as X4 keeps it: the text or its pointer, the length, the capacity (MSVC std::string).
const NAME_STRING: usize = 0x20;
/// The name's length inside the string.
const NAME_LENGTH_AT: usize = r#macro::NAME_LENGTH - r#macro::NAME;
/// The name's capacity inside the string.
const NAME_CAPACITY_AT: usize = r#macro::NAME_CAPACITY - r#macro::NAME;
/// A rotation smaller than this counts as none (C's 1e-4f).
const ROTATION_NONE: f32 = 1e-4;

/// X4's place of a component in a space's frame (C's uirep_posrot, X4's UIPosRot).
#[derive(Clone, Copy, Default)]
pub struct PosRot {
    /// The place.
    pub x: f32,
    /// The place.
    pub y: f32,
    /// The place.
    pub z: f32,
    /// The rotation.
    pub yaw: f32,
    /// The rotation.
    pub pitch: f32,
    /// The rotation.
    pub roll: f32,
}

/// A place AutopilotStart is sent with, kept 16-aligned while the call is captured (C's aligned float[4]).
#[repr(C, align(16))]
#[derive(Clone, Copy, Default)]
pub struct Place {
    /// x, y, z and the offset's fourth float.
    pub at: [f32; 4],
}

/// The bytes of `text` up to its first 0, written as snprintf "%s" writes them into `out`.
fn put_text(out: &mut [u8], text: &[u8]) {
    Row::begin(out).append_chars(text);
}

/// The component's macro name, its ',' ':' ' ' made '_' (C's uirep_macro_name): its length, 0 for none.
fn macro_name(component_at: Address, out: &mut [u8; MACRO_TEXT]) -> usize {
    out[0] = 0;
    if component_at.is_null() {
        return 0;
    }
    let Some(macro_at) = component_at.offset(component::MACRO).read::<Address>().filter(|at| !at.is_null())
    else {
        return 0;
    };
    let mut string = [0u8; NAME_STRING];
    if !macro_at.offset(r#macro::NAME).read_into(&mut string) {
        return 0;
    }
    let word = |at: usize| u64::from_ne_bytes(string[at..at + 8].try_into().expect("word"));
    let (text_at, size, capacity) = (word(0), word(NAME_LENGTH_AT), word(NAME_CAPACITY_AT));
    if size == 0 || capacity < size {
        return 0;
    }
    let n = size.min(MACRO_TEXT as u64 - 1) as usize;
    if capacity < SHORT_STRING {
        if size > SHORT_STRING - 1 {
            return 0;
        }
        out[..n].copy_from_slice(&string[..n]);
    } else if !Address::new(text_at as usize).read_into(&mut out[..n]) {
        out[0] = 0;
        return 0;
    }
    out[n] = 0;
    for letter in &mut out[..n] {
        if matches!(*letter, b',' | b':' | b' ') {
            *letter = b'_';
        }
    }
    n
}

/// X4's class name of a runtime ID, "-" for none, "fault" when X4's GetComponentClass faulted (C's
/// uirep_class_name).
fn class_name(id: u64, out: &mut [u8; CLASS_TEXT]) {
    put_text(out, b"-");
    if id == 0 || !c_api::x4_class_of_known() {
        return;
    }
    let read = guard::catch(Filter::AccessViolation, || {
        let name = c_api::x4_class_of(id);
        let mut text = [0u8; CLASS_TEXT];
        if !name.is_null() && name.read_into(&mut text[..CLASS_TEXT - 1]) {
            text[CLASS_TEXT - 1] = 0;
            put_text(out, if text[0] != 0 { &text[..] } else { &b"-"[..] });
        }
    });
    if read.is_err() {
        put_text(out, b"fault");
    }
}

/// The sector a runtime ID is in (X4's GetContextByClass "sector"), 0 for none or a fault (C's uirep_sector_of).
pub fn sector_of(id: u64) -> u64 {
    if id == 0 || !c_api::x4_context_known() {
        return 0;
    }
    guard::catch(Filter::AccessViolation, || c_api::x4_sector_of(id)).unwrap_or(0)
}

/// Why a component argument cannot be named, as text into `out` (C's uirep_describe): X4's class and the macro
/// are asked first, then the sector, in C's order.
pub fn describe(component_at: Address, id: u64, out: &mut [u8]) {
    if component_at.is_null() && id == 0 {
        Row::begin(out).word("null");
        return;
    }
    let mut macro_text = [0u8; MACRO_TEXT];
    if macro_name(component_at, &mut macro_text) == 0 {
        put_text(&mut macro_text, b"-");
    }
    let mut class_text = [0u8; CLASS_TEXT];
    class_name(id, &mut class_text);
    let mut row = Row::begin(out);
    if id == 0 {
        row.key("no_runtime_id/class").append_chars(&class_text);
        row.append_text("/macro=").append_chars(&macro_text);
        return;
    }
    let sector = sector_of(id);
    if component_at.is_null() {
        row.hex_u64("gone/id", id);
        return;
    }
    row.key("no_portable/id").append_hex_u64(id);
    row.append_text("/class=").append_chars(&class_text);
    row.append_text("/macro=").append_chars(&macro_text);
    if sector != 0 && refs_encode::check_of(sector) != 0 {
        row.append_text("/sector=").append_hex_u64(sector);
    } else {
        row.append_text("/sector=none");
    }
}

// None = as it was (nameable, or refused by the generic rule with the detail), else the refusal's reason.
/// AutopilotStart (PCVbbbk): a target with a runtime ID and no portable one becomes its sector, the offset the
/// place in the sector's frame (arguments 1 and 2 rewritten to the sector and `place`; C's uirep_ap_place).
pub fn ap_place(args: &mut [u64; ARGS], place: &mut Place, detail: &mut [u8]) -> Option<CText> {
    let target = Address::new(args[1] as usize);
    let id = targets_stub::component_id(target);
    if target.is_null() || id == 0 || refs_encode::check_of(id) != 0 {
        return None;
    }
    describe(target, id, detail);
    let sector_id = sector_of(id);
    let sector = if sector_id != 0 { c_api::component_of(sector_id) } else { Address::NULL };
    let mut offset_bytes = [0u8; VECTOR];
    if sector.is_null()
        || refs_encode::check_of(sector_id) == 0
        || !c_api::x4_position_known()
        || args[2] == 0
        || !Address::new(args[2] as usize).read_into(&mut offset_bytes)
    {
        STATE.ap_unnamed.fetch_add(1, Ordering::SeqCst);
        return None; // the generic rule refuses it: unmapped, with the detail
    }
    let offset: [f32; 4] = core::array::from_fn(|i| {
        f32::from_ne_bytes(offset_bytes[i * 4..i * 4 + 4].try_into().expect("float"))
    });
    let Ok(at) = guard::catch(Filter::AccessViolation, || c_api::x4_position(id, sector_id)) else {
        STATE.ap_unnamed.fetch_add(1, Ordering::SeqCst);
        return Some(CText::of(c"position"));
    };
    let offset_moved = offset[0] != 0.0 || offset[1] != 0.0 || offset[2] != 0.0;
    let rotated =
        at.yaw.abs() > ROTATION_NONE || at.pitch.abs() > ROTATION_NONE || at.roll.abs() > ROTATION_NONE;
    if offset_moved && rotated {
        STATE.ap_rotated.fetch_add(1, Ordering::SeqCst);
        return Some(CText::of(c"rotated"));
    }
    place.at = [at.x + offset[0], at.y + offset[1], at.z + offset[2], offset[3]];
    args[1] = sector.value() as u64;
    args[2] = c_api::place_word(place);
    STATE.ap_placed.fetch_add(1, Ordering::SeqCst);
    // the last such target for the status row (snprintf into the kept text: the bytes behind it stay)
    let mut last = STATE.ap_last.get().map(|c| c as u8);
    let mut row = Row::begin(&mut last);
    row.append_u64(c_api::stats_issued()).append_text(":").append_chars(detail);
    row.append_text("/at=").append_fixed(f64::from(place.at[0]), 0);
    row.append_text("/").append_fixed(f64::from(place.at[1]), 0);
    row.append_text("/").append_fixed(f64::from(place.at[2]), 0);
    STATE.ap_last.set(last.map(|b| b as core::ffi::c_char));
    None
}
