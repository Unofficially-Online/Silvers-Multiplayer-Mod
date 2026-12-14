//! The C wire validators, the session's single proposal buffers and the probe's status providers.
use x4::CText;
use x4::c::*;
use x4::lua::{Lua, LuaState};

use super::{inputs_apply, lua_export, status_export};
use crate::core::net::sync_view::TEXT_MAX_BYTES;
use crate::core::net::wire::{CLIENTS_MAX, LOOKAHEAD_MAX};

/// The pointer and binary length from one Lua conversion, valid while the argument stays on the stack.
pub fn argument(lua: &Lua, index: i32) -> (CText, usize) {
    let mut length = 0;
    let text = text_c(lua.state(), index, &mut length);
    (text, length)
}

/// The C method that fills a status buffer and returns its used length or zero.
pub type Status = extern "C" fn(*mut c_char, usize) -> c_int;

/// Call the status provider with the size of the method's own buffer.
pub fn status(write: Status, out: &mut [u8]) -> usize {
    write(out.as_mut_ptr().cast(), out.len()) as usize
}

x4::c_api! {
    module "core/gate_lua_wire" prefix x4gateluawire;
    functions {
        fn report_blob(tick: u64, hash: CText, blob: CText, length: usize) -> c_int =
            inputs_apply::report_blob(tick, hash, blob, length);
    }
    lua {
        lua_wire = lua_export::wire;
        lua_lookahead = lua_export::lookahead;
        lua_propose = inputs_apply::propose;
        lua_report = inputs_apply::report;
        lua_peer_links = lua_export::peer_links;
        lua_wire_crypto = lua_export::wire_crypto;
        lua_sync_view = status_export::sync_view;
        lua_lookahead_status = status_export::lookahead;
        lua_peer_status = status_export::peer;
        lua_wire_crypto_status = status_export::wire_crypto;
    }
    imports {
        fn text_c(l: LuaState, index: c_int, length: *mut usize) -> CText =
            "p_lua_tolstring(l, index, length)";
        fn configure(version: c_uint, clients: c_uint) -> c_int = "x4gate_wire(version, clients)";
        fn lookahead(k: c_uint) -> c_int = "x4gate_lookahead(k)";
        fn version() -> c_uint = "wire_version";
        fn active() -> u32 = "stats.active";
        fn accept_ui() -> c_int = "accept_ui()";
        fn issued() -> u64 = "stats.issued";
        fn reported() -> u64 = "stats.report_tick";
        fn staged_set() -> c_int = "blob_staged_set";
        fn staged_tick() -> u64 = "blob_staged_tick";
        fn staged() -> CText = "blob_staged";
        fn length(blob: CText) -> usize = "strlen(blob)";
        fn valid_blob(blob: CText, n: usize) -> c_int = "gate_blob_valid(blob, n)";
        fn matches_stage(blob: CText) -> c_int = "!strcmp(blob, blob_staged)";
        fn matches_blob(blob: CText) -> c_int = "!strcmp(blob, blob_proposal)";
        fn stage(blob: CText, n: usize) = "memcpy(blob_staged, blob, n)";
        fn set_staged_tick(tick: u64) = "(blob_staged_tick = tick)";
        fn mark_staged() = "(blob_staged_set = 1)";
        fn seal_blob(blob: CText, n: usize) = "memcpy(blob_proposal, blob, n)";
        fn valid_command(command: CText) -> c_int = "gate_command_valid(command)";
        fn matches_command(command: CText) -> c_int = "!strcmp(command, proposal)";
        fn seal_command(command: CText) = "memcpy(proposal, command, 9)";
        fn report(tick: u64, hash: CText) -> c_int = "x4gate_report(tick, hash)";
        fn used() -> c_int = "used";
        fn configure_links(m: c_int, started: c_int) -> c_int = "peer_links_configure(m, started)";
        fn configure_nat(port: c_uint, started: c_int) -> c_int = "peer_nat_configure(port, started)";
        fn configure_crypto(text: CText, n: usize) -> c_int = "wcg_configure(text, n)";
        fn sync_status(out: *mut c_char, capacity: usize) -> c_int = "sync_view_status(out, capacity)";
        fn window_status(out: *mut c_char, capacity: usize) -> c_int = "lookahead_status(out, capacity)";
        fn peer_status(out: *mut c_char, capacity: usize) -> c_int = "peer_status(out, capacity)";
        fn crypto_status(out: *mut c_char, capacity: usize) -> c_int = "wcg_status(out, capacity)";
    }
    constants {
        GATE_CLIENTS_MAX = CLIENTS_MAX;
        GATE_LOOKAHEAD_MAX = LOOKAHEAD_MAX;
        SYNC_VIEW_TEXT_MAX = TEXT_MAX_BYTES;
    }
}
