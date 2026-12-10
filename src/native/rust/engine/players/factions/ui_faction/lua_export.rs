//! The gate.ui_faction_* functions the probe and the replay's Lua core call: arming and pins, one part and one
//! record at the apply, the receipt and status text, the faction view.
use x4::lua::Lua;
use x4::{CText, Row};

use super::c_api::{self, PLAYER_SLOTS, REPLAY_EVENT_MAX};
use super::claims::COUNT as CLAIM_COUNT;
use super::faction_arm::arm;
use super::pins_verify::pins;
use super::receipt_write::{frame_text, refusals_text};
use super::records_apply::apply;
use super::records_decode::{part, ready_subject};
use super::state::STATE;
use super::types::STRING_MAX;
use super::{status_write, view_set};

/// The text before the first NUL (C's strlen over a buffer it wrote).
fn until_nul(buffer: &[u8]) -> &[u8] {
    let end = buffer.iter().position(|&b| b == 0).unwrap_or(buffer.len());
    &buffer[..end]
}

/// A slot number Lua passed: finite, whole, 1..PLAYER_SLOTS (C's isfinite / floor checks).
fn slot_ok(slot: f64) -> bool {
    x4::math::isfinite(slot)
        && x4::math::floor(slot) == slot
        && slot >= 1.0
        && slot <= f64::from(PLAYER_SLOTS)
}

/// gate.ui_faction_pins(): 1, or 0 and the first pinned function that differs (this family's or the trade
/// family's). The probe asks where the other pins are checked, before modules patch X4.
pub fn ui_faction_pins(lua: &mut Lua) -> i32 {
    let mut why = [0u8; 40];
    let ok = c_api::accept_ui() != 0 && pins();
    if ok && c_api::trade_pins() == 0 {
        Row::begin(&mut why).append_text("pins_ui_trade:").append_hex(c_api::pin_failed_rva());
        lua.push_number(0.0);
        lua.push_text(until_nul(&why));
        return 2;
    }
    lua.push_flag(ok);
    if ok {
        return 1;
    }
    Row::begin(&mut why).append_text("pins_ui_faction:").append_hex(c_api::pin_failed_rva());
    lua.push_text(until_nul(&why));
    2
}

/// gate.ui_faction(): 1 and the number of claimed entries, or 0 and why. After gate.ui_replay and gate.ui_guard,
/// before the first tick.
pub fn ui_faction(lua: &mut Lua) -> i32 {
    let ok = c_api::accept_ui() != 0 && arm();
    lua.push_flag(ok);
    if ok {
        lua.push_number(CLAIM_COUNT as f64);
        return 2;
    }
    lua.push_text(STATE.arm_why.get().bytes().expect("uifac_arm_why"));
    2
}

/// gate.ui_faction_part(slot, hex): one part at its apply, every client: 0 more to come; 1, the claim's name and its
/// subject (decimal runtime ID, '' none, 'gone'); nil and why when torn; malformed or differing subjects stop.
pub fn ui_faction_part(lua: &mut Lua) -> i32 {
    let slot = lua.number(1);
    let text = lua.text(2);
    let mut data = [0u8; REPLAY_EVENT_MAX as usize];
    let mut n = 0u32;
    let mut why = CText::NULL;
    let mut r = -2;
    if c_api::accept_ui() != 0
        && STATE.armed.is_set()
        && slot_ok(slot)
        && let Some(text) = text
        && text.len() <= 2 * REPLAY_EVENT_MAX as usize
        && c_api::unhex(text, &mut data, &mut n) != 0
    {
        r = part(x4::float::to_u32_c(slot), Some(&data[..n as usize]), n, &mut why);
    }
    if r == 0 {
        lua.push_number(0.0);
        return 1;
    }
    if r == 1 {
        let mut name = CText::of(c"?");
        let mut runtime = 0u64;
        let s = ready_subject(x4::float::to_u32_c(slot), &mut name, &mut runtime);
        if s < 0 {
            c_api::async_fail(CText::of(c"ui_ref_mismatch"));
            lua.push_nil();
            lua.push_text(b"mismatch");
            return 2;
        }
        let mut decimal = [0u8; 24];
        let mut m = 0usize;
        if s == 1 {
            let mut row = Row::begin(&mut decimal);
            row.append_u64(runtime);
            m = row.len();
        } else if s == 2 {
            let mut row = Row::begin(&mut decimal);
            row.append_text("gone");
            m = row.len();
        }
        lua.push_number(1.0);
        lua.push_text(name.bytes().expect("claim name"));
        lua.push_text(&decimal[..m]);
        return 3;
    }
    if r == -2 && STATE.armed.is_set() {
        c_api::async_fail(if why.is_null() { CText::of(c"ui_faction") } else { why });
    }
    let why = if why.is_null() { CText::of(c"ui_faction") } else { why };
    lua.push_nil();
    lua.push_text(why.bytes().expect("why"));
    2
}

/// gate.ui_faction_run(slot, faction ID, Lua verdict or nil): the slot's whole record during the apply; 1 and what
/// ran, or 0 and what was skipped (the same everywhere); a stop answers 0 and why.
pub fn ui_faction_run(lua: &mut Lua) -> i32 {
    let slot = lua.number(1);
    let faction = lua.text(2);
    let refused = lua.text(3);
    let mut what = [0u8; 160];
    what[..14].copy_from_slice(b"ui_faction_run");
    let mut r = -1;
    if c_api::accept_ui() != 0 && STATE.armed.is_set() && c_api::replaying() != 0 && slot_ok(slot) {
        STATE.self_text.with_mut(|s| {
            s[0] = 0;
            if let Some(f) = faction
                && f.len() <= STRING_MAX as usize
            {
                s[..f.len()].copy_from_slice(f);
                s[f.len()] = 0;
            }
        });
        let verdict = STATE.verdict.with_mut(|v| {
            v[0] = 0;
            if let Some(b) = refused
                && !b.is_empty()
            {
                let k = b.len().min(v.len() - 1);
                v[..k].copy_from_slice(&b[..k]);
                v[k] = 0;
            }
            v[0] != 0
        });
        let verdict = if verdict { c_api::verdict_text() } else { CText::NULL };
        r = apply(x4::float::to_u32_c(slot), c_api::self_text(), verdict, &mut what);
    }
    // the answer outlives the call: uirep_async_fail keeps the pointer (C's points into a dead stack frame)
    STATE.what.with_mut(|kept| kept.copy_from_slice(&what));
    if r < 0 && STATE.armed.is_set() {
        let mismatch = until_nul(&what) == b"ui_ref_mismatch";
        c_api::async_fail(if mismatch { CText::of(c"ui_ref_mismatch") } else { c_api::what_text() });
    }
    lua.push_flag(r > 0);
    lua.push_text(until_nul(&what));
    2
}

/// gate.ui_faction_frame(): the receipt's part (UIFAC_1:...), nil when off.
pub fn ui_faction_frame(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    let n = if c_api::accept_ui() != 0 && STATE.armed.is_set() { frame_text(&mut out, true) } else { 0 };
    push_text_or_nil(lua, &out, n);
    1
}

/// gate.ui_faction_state(): the same without the hash.
pub fn ui_faction_state(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    let n = if c_api::accept_ui() != 0 && STATE.armed.is_set() { frame_text(&mut out, false) } else { 0 };
    push_text_or_nil(lua, &out, n);
    1
}

/// gate.ui_faction_status(): the status row, nil when off.
pub fn ui_faction_status(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 512];
    let n = if c_api::accept_ui() != 0 && STATE.armed.is_set() {
        let mut row = Row::begin(&mut out);
        status_write::status(&mut row);
        row.end()
    } else {
        0
    };
    push_text_or_nil(lua, &out, n);
    1
}

/// gate.ui_faction_refusals(): this client's capture refusals since the last call, "tick:what:why,..."; nil when
/// none.
pub fn ui_faction_refusals(lua: &mut Lua) -> i32 {
    let mut out = [0u8; 2048];
    let n = if c_api::accept_ui() != 0 && STATE.armed.is_set() { refusals_text(&mut out) } else { 0 };
    push_text_or_nil(lua, &out, n);
    1
}

/// gate.ui_faction_view(1): open the faction view (1 opened, 2 open already, 0 not needed, -1 refused);
/// gate.ui_faction_view(0): close it, 0 when X4's player faction changed inside (the replay stops).
pub fn ui_faction_view(lua: &mut Lua) -> i32 {
    let on = lua.number(1);
    let mut r = -1;
    if c_api::accept_ui() != 0 && STATE.armed.is_set() {
        if on == 1.0 {
            r = view_set::enter();
        } else if on == 0.0 {
            r = view_set::restore();
            if r == 0 {
                c_api::async_fail(CText::of(c"ui_faction_view"));
            }
        }
    }
    lua.push_number(f64::from(r));
    1
}

/// The first `n` bytes, or nil for 0 (C's pushlstring / pushnil).
fn push_text_or_nil(lua: &mut Lua, out: &[u8], n: i32) {
    if n != 0 {
        lua.push_text(&out[..n as usize]);
    } else {
        lua.push_nil();
    }
}
