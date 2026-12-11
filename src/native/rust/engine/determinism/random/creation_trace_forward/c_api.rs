//! What the C unit sees of the creation trace's forwarders while C code still reads them
//! (tools/dev/rust_shell.py), the nine entries X4 calls (x4::return_address_hook!: C's noinline functions
//! reading their return address) and the calls into the C neighbours: the trace records
//! (diagnostics/traces/creation_trace), the creation RNG scope (creation_rng), the spawn RNG scope
//! (spawn_rng), the registry, the stack walk, the thunk page and the image. All of them are C expressions, so
//! a standalone test program supplies its own (test_creation_forward.c).
use x4::Address;
use x4::c::{Opaque, c_int, c_uint};

use super::types::{CHAIN_FRAMES, THUNK_FIRST, kind};
use super::{forward_run, scoped_run};

// ---- The entries X4 calls (x4/thunk_emit.h takes their addresses under the C names: c_kept_hook.h) ----

x4::return_address_hook!(x4ctf_creation_generate, forward_run::generate, 10);
x4::return_address_hook!(x4ctf_creation_initialize, forward_run::initialize, 9);
x4::return_address_hook!(x4ctf_creation_pilot, forward_run::pilot, 7);
x4::return_address_hook!(x4ctf_creation_navigation, forward_run::navigation, 6);
x4::return_address_hook!(x4ctf_creation_agent, forward_run::agent, 4);
x4::return_address_hook!(x4ctf_creation_setter, forward_run::setter, 3);
x4::return_address_hook!(x4ctf_creation_random, forward_run::random, 2);
x4::return_address_hook!(x4ctf_creation_event_query, forward_run::event_query, 5);
x4::return_address_hook!(x4ctf_creation_post, forward_run::post, 4);

// ---- The C neighbours ----

/// Opens the trace record of a call of `kind` from `caller` with its arguments (creation_enter); its index.
pub fn enter(kind: u32, caller: usize, args: &[u64]) -> u32 {
    enter_c(kind, caller, args.as_ptr(), args.len() as c_uint)
}

/// Closes trace record `index` with the call's answer (creation_leave).
pub fn leave(index: u32, result: u64, answer: u32) {
    leave_c(index, result, answer);
}

/// Aborts trace record `index` (creation_abort).
pub fn abort(index: u32) {
    abort_c(index);
}

/// The registry follows record `index` (registry_creation_trace, edge `edge`).
pub fn registry_trace(index: u32, edge: u32) {
    registry_trace_c(index, edge);
}

/// Opens the creation RNG scope of record `index` (creation_rng_begin); its handle into `*scope`.
pub fn rng_begin(index: u32, kind: u32, caller: usize, args: &[u64], scope: *mut c_uint) {
    rng_begin_c(index, kind, caller, args.as_ptr(), scope);
}

/// The creation RNG scope `scope` as X4's original begins (creation_rng_original).
pub fn rng_original(scope: u32) {
    rng_original_c(scope);
}

/// Closes the creation RNG scope `scope`, `normal` 0 when X4's original unwound (creation_rng_end).
pub fn rng_end(scope: u32, normal: c_int) {
    rng_end_c(scope, normal);
}

/// Opens the spawn RNG scope on X4's generator state `state` into `scope` (spawn_rng_begin fills it).
pub fn spawn_begin(state: usize, scope: *mut SpawnScope) {
    spawn_begin_c(state, scope);
}

/// The spawn RNG scope keys this Generate (its `active`).
pub fn spawn_active(scope: *mut SpawnScope) -> bool {
    spawn_active_c(scope) != 0
}

/// The call site's 9.00 RVA into the spawn scope (its `site`; 0 outside the image).
pub fn spawn_site_set(scope: *mut SpawnScope, site: u64) {
    spawn_site_set_c(scope, site);
}

/// Image frame `k` above the call site into the spawn scope (its `chain[k]`).
pub fn spawn_chain_set(scope: *mut SpawnScope, k: u32, rva: u32) {
    spawn_chain_set_c(scope, k, rva);
}

/// Closes the spawn RNG scope, `normal` 0 when X4's original unwound (spawn_rng_end).
pub fn spawn_end(scope: *mut SpawnScope, normal: c_int) {
    spawn_end_c(scope, normal);
}

/// The bytes of C's spawn_rng_scope.
pub fn spawn_scope_bytes() -> usize {
    spawn_scope_bytes_c()
}

/// The return addresses of this thread's stack, innermost first (the gate's walk, x4/unwind.h); how many.
pub fn unwind_capture(frames: &mut [Opaque; CHAIN_FRAMES]) -> u16 {
    unwind_capture_c(frames.as_mut_ptr())
}

/// The code at byte `offset` of the thunk page (a creation slot: X4's moved entry bytes and the jump back).
pub fn thunk_slot(offset: u32) -> Address {
    thunk_slot_c(offset)
}

/// X4's code at 9.00 RVA `rva` in this image (C's X4P).
pub fn image_function(rva: u32) -> Address {
    image_function_c(rva)
}

/// The image's base (C's `(uintptr_t)image`).
pub fn image_base() -> usize {
    image_base_c()
}

/// The 9.00 RVA of `address` in this image (C's X4R; meaningful only inside the image).
pub fn rva_of(address: usize) -> usize {
    rva_of_c(address)
}

x4::c_api! {
    module "determinism/random/creation_trace_forward" prefix x4ctf;
    functions {
        fn creation_generate_execute(
            original: Option<
                extern "C" fn(usize, usize, usize, usize, u8, usize, usize, c_uint, u8, u8) -> usize>,
            caller: usize, a: usize, b: usize, c: usize, d: usize, e: u8, f: usize, g: usize, h: c_uint,
            i: u8, j: u8) -> usize =
            scoped_run::generate(original.expect("creation_generate_execute: original"), caller, a, b, c, d,
                e, f, g, h, i, j);
        fn creation_navigation_execute(original: Option<extern "C" fn(usize, usize, usize, usize, u8, u8)>,
            caller: usize, a: usize, b: usize, c: usize, d: usize, e: u8, f: u8) =
            scoped_run::navigation(original.expect("creation_navigation_execute: original"), caller, a, b, c,
                d, e, f);
    }
    imports {
        fn enter_c(kind: c_uint, caller: usize, args: *const u64, count: c_uint) -> c_uint =
            "creation_enter(kind, caller, args, count)";
        fn leave_c(index: c_uint, result: u64, answer: c_uint) = "creation_leave(index, result, answer)";
        fn abort_c(index: c_uint) = "creation_abort(index)";
        fn registry_trace_c(index: c_uint, edge: c_uint) = "registry_creation_trace(index, edge)";
        fn rng_begin_c(index: c_uint, kind: c_uint, caller: usize, args: *const u64, scope: *mut c_uint) =
            "creation_rng_begin(index, kind, caller, args, scope)";
        fn rng_original_c(scope: c_uint) = "creation_rng_original(scope)";
        fn rng_end_c(scope: c_uint, normal: c_int) = "creation_rng_end(scope, normal)";
        fn spawn_begin_c(state: usize, scope: *mut SpawnScope) = "spawn_rng_begin(state, scope)";
        fn spawn_active_c(scope: *mut SpawnScope) -> c_int = "scope->active != 0";
        fn spawn_site_set_c(scope: *mut SpawnScope, site: u64) = "scope->site = site";
        fn spawn_chain_set_c(scope: *mut SpawnScope, k: c_uint, rva: u32) = "scope->chain[k] = rva";
        fn spawn_end_c(scope: *mut SpawnScope, normal: c_int) = "spawn_rng_end(scope, normal)";
        fn spawn_scope_bytes_c() -> usize = "sizeof(spawn_rng_scope)";
        fn unwind_capture_c(frames: *mut Opaque) -> u16 = "unwind_capture(0, 16, frames, NULL)";
        fn thunk_slot_c(offset: c_uint) -> Address = "thunk + offset";
        fn image_function_c(rva: c_uint) -> Address = "X4P(rva)";
        fn image_base_c() -> usize = "(uintptr_t)image";
        fn rva_of_c(address: usize) -> usize = "X4R(address)";
    }
    constants {
        CREATION_GENERATE = kind::GENERATE;
        CREATION_INITIALIZE = kind::INITIALIZE;
        CREATION_PILOT = kind::PILOT;
        CREATION_NAVIGATION = kind::NAVIGATION;
        CREATION_AGENT = kind::AGENT;
        CREATION_SETTER = kind::SETTER;
        CREATION_RANDOM = kind::RANDOM;
        CREATION_EVENT_QUERY = kind::EVENT_QUERY;
        CREATION_POST = kind::POST;
        CREATION_THUNK_FIRST = THUNK_FIRST;
    }
    c_includes {
        "determinism/random/creation_trace_forward/c_kept_hook.h";
    }
    opaque {
        type spawn_rng_scope = SpawnScope;
    }
}
