//! The most recent navigation check, plus the snapshot actor row returned to Lua.
use core::ffi::CStr;

use x4::{Address, CText, Row};

use super::actors_verify::Checks;
use super::c_api as c;
use super::{binding_set, x4_needs};

/// Describe an optional back-reference to the actor being checked.
fn owner(pointer: Address, ship: Address) -> &'static str {
    if pointer.is_null() {
        "-"
    } else if pointer == ship {
        "object"
    } else {
        "other"
    }
}

/// Describe whether this pointer can name agent state slots.
fn slots(pointer: Address) -> &'static str {
    if pointer.is_null() {
        "-"
    } else if x4_needs::low(pointer) {
        "low"
    } else {
        "set"
    }
}

/// Distinguish the expected parameters from another non-null address.
fn parameters(checks: &Checks) -> &'static str {
    if checks.parameters.is_null() {
        "-"
    } else if !checks.slots.is_null() && checks.parameters == x4_needs::agent(checks.slots) {
        "agent"
    } else {
        "other"
    }
}

/// Always report the check, even when all pointers have been accepted.
pub fn checks(values: &Checks, reason: &'static CStr) {
    let table = x4_needs::controller_rva(values.table);
    let mut row = c::check_row();
    row.append_text("check=").append_ctext(CText::of(reason));
    if reason == c"object" {
        row.append_text(":").append_ctext(c::object_check());
    }
    row.append_text(" ctrl=").append_text(if values.controller.is_null() { "null" } else { "set" });
    row.append_text(" ctrl_vt=").append_hex_u64(table);
    row.append_text(" owner=").append_text(owner(values.owner, values.ship));
    row.append_text(" slots=").append_text(slots(values.slots));
    row.append_text(" parameters=").append_text(parameters(values));
    row.append_text(" agent_owner=").append_text(owner(values.agent_owner, values.ship));
}

/// Preserve the previous diagnostic before replacing it with the join comparison.
pub fn mismatch(want: u32, have: u32) {
    let old = c::copy_check();
    let mut row = c::check_row();
    row.append_text("session=").append_ctext(binding_set::name(want));
    row.append_text(" joiner=").append_ctext(binding_set::name(have));
    row.append_text(" ").append_chars(&old);
}

/// Emit the first navigation sample with its raw time and random words at exactly sixteen digits.
pub fn actor(row: &mut Row<'_>, i: usize) -> usize {
    row.append_text("id=").append_uint(i as u32 + 1);
    row.append_text(" saved=").append_hex64(c::saved(i));
    row.append_text(" runtime=").append_hex64(c::runtime(i));
    let kind = c::kind(i);
    row.append_text(" flight=").append_ctext(if kind.is_null() { CText::of(c"disabled") } else { kind });
    row.append_text(" bound_tick=").append_u64(c::bound_tick.get());
    row.append_text(" prepared_tick=").append_u64(c::prepared_tick.get());
    row.append_text(" nav_tick=").append_u64(c::nav_tick(i));
    row.append_text(" nav_calls=").append_u64(c::nav_calls(i));
    row.append_text(" initialized=").append_uint(c::nav_initialized(i));
    row.append_text(" time=").append_hex64(c::nav_time(i));
    row.append_text(" deadline_before=").append_hex64(c::deadline_before(i));
    row.append_text(" deadline_after=").append_hex64(c::deadline_after(i));
    row.append_text(" rng_before=").append_hex64(c::rng_before(i));
    row.append_text(" rng_after=").append_hex64(c::rng_after(i));
    row.len()
}
