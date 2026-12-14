//! A scripted plan (native_gate_ui_build_script 'plan', gate.ui_build_plan): the text
//! "macro,connection,pred,predconnection,x,y,z;..." ('-' for none, the identity rotation) becomes the record a
//! person's confirm makes, without a construction map, and goes into this client's open batch.
use x4::{Address, CText};

use super::c_api::{self, Writer};
use super::names_read::{find_connection, find_macro};
use super::plan_encode::{head_write, transform_write};
use super::state::STATE;
use super::types::{ENTRIES_MAX, NONE, SPEC_BYTES, SPEC_FIELDS, TRANSFORM_WORDS};

/// The family a scripted plan's claim belongs to (ui_replay's UIREP_FAMILY_BUILD, compared in c_api).
const BUILD_FAMILY: u32 = c_api::FAMILY_BUILD;

/// The bytes of the NUL-terminated text at `at` in the split copy.
fn field(text: &[u8; SPEC_BYTES], at: usize) -> &[u8] {
    let end = text[at..].iter().position(|&byte| byte == 0).map_or(SPEC_BYTES, |n| at + n);
    &text[at..end]
}

/// `text`'s pieces from `at` on: each ends at the next `separator`, which becomes a NUL (C's strchr walk); rows
/// stop at an empty rest, fields do not. The pieces' starts, how many.
fn split<const N: usize>(
    text: &mut [u8],
    at: usize,
    separator: u8,
    stop_at_empty: bool,
) -> ([usize; N], usize) {
    let mut starts = [0usize; N];
    let mut count = 0;
    let mut rest = Some(at);
    while let Some(s) = rest {
        if (stop_at_empty && text[s] == 0) || count >= N {
            break;
        }
        starts[count] = s;
        count += 1;
        let end = text[s..].iter().position(|&byte| byte == 0).map_or(text.len(), |n| s + n);
        match text[s..end].iter().position(|&byte| byte == separator) {
            Some(n) => {
                text[s + n] = 0;
                rest = Some(s + n + 1);
            }
            None => rest = None,
        }
    }
    (starts, count)
}

/// A scripted plan into the record after the head; the writer's why says why when it is refused (C's
/// uicons_spec_out).
pub fn spec_write(w: Writer, container: u64, spec: CText) {
    if w.failed() {
        return;
    }
    if c_api::ready() == 0 {
        w.set_why(c"plan_off");
        return;
    }
    if head_write(w, container).is_null() {
        return;
    }
    let spec = spec.bytes().expect("uicons_script_plan spec");
    if spec.len() >= SPEC_BYTES {
        w.set_why(c"spec");
        return;
    }
    let (rows, count) = STATE.spec_text.0.with_mut(|text| {
        text[..spec.len()].copy_from_slice(spec);
        text[spec.len()] = 0;
        split::<ENTRIES_MAX>(text, 0, b';', true)
    });
    w.u32(0);
    w.u8(0);
    w.u16(count as u32);
    let mut macros = [Address::NULL; ENTRIES_MAX];
    for (index, &row) in rows[..count].iter().enumerate() {
        if w.failed() {
            break;
        }
        let (fields, found) = STATE.spec_text.0.with_mut(|text| split::<SPEC_FIELDS>(text, row, b',', false));
        if found != SPEC_FIELDS {
            w.set_why(c"spec");
            return;
        }
        if !row_write(w, &fields, index, &mut macros) {
            return;
        }
    }
}

/// Row `index` of a scripted plan into the record: false when it is refused (the writer's why is set).
fn row_write(
    w: Writer,
    fields: &[usize; SPEC_FIELDS],
    index: usize,
    macros: &mut [Address; ENTRIES_MAX],
) -> bool {
    let text = STATE.spec_text.0.load();
    let none = |at: usize| field(&text, at) == b"-";
    let [name, connection, predecessor, predecessor_connection, x, y, z] = *fields;
    macros[index] = find_macro(field(&text, name));
    if macros[index].is_null() {
        w.set_why(c"macro");
        return false;
    }
    w.u64(0);
    w.text_at(c_api::spec_text_at(name), false);
    let has_connection = !none(connection);
    if has_connection && find_connection(macros[index], field(&text, connection)).is_null() {
        w.set_why(c"connection");
        return false;
    }
    w.text_at(if has_connection { c_api::spec_text_at(connection) } else { Address::NULL }, true);
    let pred = if none(predecessor) { NONE } else { c_api::parse_unsigned(c_api::spec_text_at(predecessor)) };
    if pred != NONE && pred as usize >= index {
        w.set_why(c"order");
        return false;
    }
    w.u16(pred);
    let has_predecessor_connection = !none(predecessor_connection);
    if has_predecessor_connection
        && (pred == NONE
            || find_connection(macros[pred as usize], field(&text, predecessor_connection)).is_null())
    {
        w.set_why(c"connection");
        return false;
    }
    let at =
        if has_predecessor_connection { c_api::spec_text_at(predecessor_connection) } else { Address::NULL };
    w.text_at(at, true);
    let mut v = [0f32; TRANSFORM_WORDS];
    v[0] = c_api::parse_float(c_api::spec_text_at(x));
    v[1] = c_api::parse_float(c_api::spec_text_at(y));
    v[2] = c_api::parse_float(c_api::spec_text_at(z));
    // The position with w 0, then the identity rows.
    v[4] = 1.0;
    v[9] = 1.0;
    v[14] = 1.0;
    transform_write(w, &v.map(f32::to_bits));
    w.u8(0);
    true
}

/// gate.ui_build_plan: a scripted plan of this client's slot into the open batch (C's uicons_script_plan).
/// Ok when it is in, Err(why) otherwise: a row, nothing anywhere.
pub fn script_plan(container: u64, spec: CText) -> Result<(), CText> {
    let claim = (0..c_api::claim_count()).rev().find(|&i| c_api::claim_is_plan(i) != 0);
    let Some(claim) = claim.filter(|_| {
        c_api::build_armed() != 0 && c_api::families() & BUILD_FAMILY != 0 && c_api::ready() != 0
    }) else {
        return Err(CText::of(c"plan_off"));
    };
    if c_api::capture_now() == 0 || c_api::probe_frame() != 0 {
        return Err(CText::of(c"not_local"));
    }
    let slot = c_api::capture_slot();
    if let Some(why) = c_api::slot_refusal(claim, slot) {
        c_api::note(claim, why);
        return Err(why);
    }
    let object = c_api::component_of(container);
    let own =
        if c_api::factions() != 0 && slot >= 2 { c_api::slot_faction(slot) } else { c_api::player_faction() };
    if object.is_null() || own.is_null() || c_api::owner_of(object) != own {
        let why = CText::of(if object.is_null() { c"unmapped" } else { c"owner" });
        c_api::note(claim, why);
        return Err(why);
    }
    for attempt in 0..2 {
        let w = c_api::script_writer();
        w.start();
        w.component(container, false);
        spec_write(w, container, spec);
        if w.failed() {
            let why = w.why();
            c_api::note(claim, why);
            return Err(why);
        }
        let appended = w.append(claim);
        if appended > 0 {
            c_api::count_build_captured();
            c_api::count_captured();
            return Ok(());
        }
        if appended == 0 || attempt != 0 || c_api::open_records() == 0 {
            break;
        }
        c_api::flush(c"full");
    }
    let why = CText::of(c"too_long");
    c_api::note(claim, why);
    Err(why)
}
