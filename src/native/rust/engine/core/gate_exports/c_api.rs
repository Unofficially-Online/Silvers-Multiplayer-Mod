//! The six public prototypes. Use direct Rust symbols for the DLL forwarders in c_kept.h.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use x4::CText;
use x4::c::*;

use super::{session_apply, wire_set};
use crate::core::net::wire::{CLIENTS_MAX, LOOKAHEAD_MAX};

/// Check the caller before UI adoption and copy C's complete record with its original layout.
fn poll(out: *mut GateStats) -> c_int {
    if out.is_null() || accept_ui() == 0 {
        return 0;
    }
    copy_stats(out);
    1
}

x4::c_api! {
    module "core/gate_exports" prefix x4gateapi;
    functions {
        #[hook] fn x4gate_start(slot: c_uint, port: c_uint, token: CText, timeout: c_uint,
                                initial_digest: CText) -> c_int =
            start(slot, port, token, timeout, initial_digest);
        #[hook] fn x4gate_wire(version: c_uint, clients: c_uint) -> c_int =
            flag(wire_set::configure(version, clients));
        #[hook] fn x4gate_lookahead(k: c_uint) -> c_int = flag(wire_set::lookahead(k));
        #[hook] fn x4gate_report(tick: u64, hash: CText) -> c_int = flag(session_apply::report(tick, hash));
        #[hook] fn x4gate_poll(out: *mut GateStats) -> c_int = poll(out);
        #[hook] fn x4gate_stop() -> c_int = flag(session_apply::stop());
    }
    imports {
        fn start(slot: c_uint, port: c_uint, token: CText, timeout: c_uint, initial: CText) -> c_int =
            "start_gate(slot, port, token, timeout, initial, 0)";
        fn used() -> c_int = "used";
        fn version() -> c_uint = "wire_version";
        fn clients() -> c_uint = "wire_clients";
        fn window() -> c_uint = "wire_lookahead";
        fn adaptive() -> c_int = "wire_adaptive";
        fn set_version(v: c_uint) = "(wire_version = v)";
        fn set_clients(n: c_uint) = "(wire_clients = n)";
        fn set_window(k: c_uint) = "(wire_lookahead = k)";
        fn clear_adaptive() = "(wire_adaptive = 0)";
        fn active() -> u32 = "stats.active";
        fn accept_ui() -> c_int = "accept_ui()";
        fn issued() -> u64 = "stats.issued";
        fn valid_digest(hash: CText) -> c_int = "valid_hex(hash, 64)";
        fn reported() -> u64 = "stats.report_tick";
        fn matches_digest(hash: CText) -> c_int = "!strcmp(hash, digest)";
        fn set_digest(hash: CText) = "strcpy(digest, hash)";
        fn set_reported(tick: u64) = "(stats.report_tick = tick)";
        fn copy_stats(out: *mut GateStats) = "(*out = stats)";
        fn ui_thread() -> u32 = "ui_thread";
        fn finish(reason: c_uint) = "finish(reason)";
        fn restored() -> u32 = "stats.restored";
    }
    constants {
        GATE_CLIENTS_MAX = CLIENTS_MAX;
        GATE_LOOKAHEAD_MAX = LOOKAHEAD_MAX;
    }
    c_includes {
        "core/gate_exports/c_kept.h";
    }
    opaque {
        type gate_stats = GateStats;
    }
}
