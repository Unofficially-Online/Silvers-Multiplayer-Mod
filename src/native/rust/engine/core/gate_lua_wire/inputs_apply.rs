//! Stage a protocol 3 blob, then seal a blob or protocol 2 command alongside the digest.
use x4::lua::Lua;
use x4::{CText, float, math};

use super::c_api;
use crate::core::net::wire::COMMAND_HEX;

/// A missing input uses this tick's stage or the empty blob. An explicit input must agree with the stage.
fn resolve_blob(tick: u64, blob: CText, length: usize) -> Option<(CText, usize)> {
    let staged = c_api::staged_set() != 0 && c_api::staged_tick() == tick;
    if blob.is_null() {
        let selected = if staged { c_api::staged() } else { CText::of(c"") };
        return Some((selected, c_api::length(selected)));
    }
    if c_api::valid_blob(blob, length) == 0 || (staged && c_api::matches_stage(blob) == 0) {
        return None;
    }
    Some((blob, length))
}

/// Reject a changed repeat before reporting. Seal the bytes and their NUL only on success.
pub fn report_blob(tick: u64, hash: CText, blob: CText, length: usize) -> i32 {
    let Some((value, size)) = resolve_blob(tick, blob, length) else {
        return 0;
    };
    if c_api::reported() == tick && c_api::matches_blob(value) == 0 {
        return 0;
    }
    let result = c_api::report(tick, hash);
    if result != 0 {
        c_api::seal_blob(value, size + 1);
    }
    result
}

/// Change the pending proposal until the tick is reported, then only compare with the seal.
fn stage(tick: f64, blob: CText, length: usize) -> bool {
    if c_api::version() != 3
        || c_api::active() == 0
        || c_api::accept_ui() == 0
        || !math::isfinite(tick)
        || tick < 0.0
        || float::floor(tick) != tick
        || float::to_u64_c(tick) != c_api::issued()
        || c_api::valid_blob(blob, length) == 0
    {
        return false;
    }
    if c_api::reported() == c_api::issued() {
        return c_api::matches_blob(blob) != 0;
    }
    c_api::stage(blob, length + 1);
    c_api::set_staged_tick(c_api::issued());
    c_api::mark_staged();
    true
}

/// Read both arguments before testing the protocol and UI thread.
pub fn propose(lua: &mut Lua) -> i32 {
    let tick = lua.number(1);
    let (blob, length) = c_api::argument(lua, 2);
    lua.push_flag(stage(tick, blob, length));
    1
}

/// A missing protocol 2 input means the zero command. A bad length stops before the tick is read.
fn report_command(lua: &Lua, command: CText, length: usize) -> i32 {
    let command = if command.is_null() {
        CText::of(c"00000000")
    } else if length == COMMAND_HEX {
        command
    } else {
        return 0;
    };
    let tick = float::to_u64_c(lua.number(1));
    if c_api::valid_command(command) == 0
        || (c_api::reported() == tick && c_api::matches_command(command) == 0)
    {
        return 0;
    }
    let result = c_api::report(tick, lua.text_c(2));
    if result != 0 {
        c_api::seal_command(command);
    }
    result
}

/// Read the input first. Unlike propose, both report paths cast the tick without a whole-number test.
pub fn report(lua: &mut Lua) -> i32 {
    let (command, length) = c_api::argument(lua, 3);
    let result = if c_api::version() == 3 {
        report_blob(float::to_u64_c(lua.number(1)), lua.text_c(2), command, length)
    } else {
        report_command(lua, command, length)
    };
    lua.push_number(f64::from(result));
    1
}
