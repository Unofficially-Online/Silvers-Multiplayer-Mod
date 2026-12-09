//! What the C unit sees of present RNG while C code still reads it (tools/dev/rust_shell.py). The page, the
//! pins, the entry jumps, the arming, the check and SpawnEffect's return-address shim stay C (c_kept*.h).
use x4::c::{Opaque, Volatile, Word, c_char, c_int, c_uint};
use x4::{Address, Row};

use super::state::STATE;
use super::types::{
    COMBAT_TRAMPOLINE, CombatFn, DOMAIN, EFFECT_TRAMPOLINE, ENTRIES, EffectArgs, EffectFn, EffectIds,
    EffectRow, ROWS,
};
use super::{combats_apply, effects_apply, ids_count, lua_export, status_write};

/// Tests' seam for the thread's word (C's prng_word_test).
pub type WordTest = extern "C" fn() -> *mut u64;
/// Tests' seam for the view scope (C's prng_scope_test).
pub type ScopeTest = extern "C" fn() -> c_uint;
/// Tests' SpawnEffect original (C's prng_effect_original_test).
pub type EffectTest = EffectFn;
/// Tests' combat check original (C's prng_combat_original_test).
pub type CombatTest = CombatFn;
/// Tests' unpicked check (C's prng_unpicked_test).
pub type UnpickedTest = extern "C" fn(Opaque) -> c_int;

/// The thread's X4 word: the tests' seam when set, else actor all's TLS word; None without one (C's
/// `prng_word_test ? prng_word_test() : actor_all_tls_rng()`).
pub fn thread_word() -> Option<Word<u64>> {
    match STATE.word_test.get() {
        Some(test) => Word::from_c(test()),
        None => Word::from_c(actor_all_tls_rng_c()),
    }
}

/// The view scope of the call: the tests' seam when set, else view_ui_scope().
pub fn view_scope() -> u32 {
    match STATE.scope_test.get() {
        Some(test) => test(),
        None => view_ui_scope_c(),
    }
}

/// The call is in no client-local scope (C's VIEW_UI_NONE).
pub fn scope_none() -> u32 {
    view_ui_none_c()
}

/// SpawnEffect's trampoline on the page (C calls `prng_page + 0x40` unchecked: a NULL page faults there).
pub fn effect_trampoline() -> EffectFn {
    STATE.page.get().offset(EFFECT_TRAMPOLINE).as_c_fn::<EffectFn>().expect("present_rng page")
}

/// The combat check's trampoline on the page (C's `prng_page + 0x80`).
pub fn combat_trampoline() -> CombatFn {
    STATE.page.get().offset(COMBAT_TRAMPOLINE).as_c_fn::<CombatFn>().expect("present_rng page")
}

/// C's lockstep_seed.
pub fn lockstep_seed(domain: u64, tick: u64, a: u64, b: u64, c: u64, d: u64) -> u64 {
    lockstep_seed_c(domain, tick, a, b, c, d)
}

/// Generator steps from one word to another; u32::MAX when not known (C's actor_all_steps).
pub fn rng_steps(from: u64, to: u64) -> u32 {
    actor_all_steps_c(from, to)
}

/// The portable key of a runtime ID and its class (C's world_identity_key).
pub fn world_identity_key(runtime: u64, key_class: &mut u32) -> u64 {
    world_identity_key_c(runtime, key_class)
}

/// World identity's class "no portable key" (C's WORLD_KEY_NONE).
pub fn key_none() -> u32 {
    world_key_none_c()
}

/// runtime_ids' shared route (C's RID_ROUTE_SHARED).
pub fn route_shared() -> u32 {
    rid_route_shared_c()
}

/// runtime_ids' load-effect depth up (C's ++rid_load_effect_depth).
pub fn load_effect_depth_bump() {
    load_effect_depth_bump_c();
}

/// runtime_ids' load-effect depth down (C's --rid_load_effect_depth).
pub fn load_effect_depth_drop() {
    load_effect_depth_drop_c();
}

/// The kept C arming with `swap` (C's prng_arm_mode).
pub fn arm_mode(swap: u32) -> bool {
    arm_mode_c(swap) != 0
}

/// A status method may answer now (core/gate.c).
pub fn accept_ui() -> bool {
    accept_ui_c() != 0
}

x4::c_api! {
    module "determinism/random/present_rng" prefix x4prng;
    state {
        prng_installed: c_int = STATE.installed;
        prng_on: c_uint = STATE.on;
        prng_swap: c_uint = STATE.swap;
        prng_page: Address = STATE.page;
        prng_patched: [[u8; 5]; 2] = STATE.patched;
        prng_why: *const c_char = STATE.why;
        prng_check_why: *const c_char = STATE.check_why;
        prng_failures: Volatile<i64> = STATE.failures;
        prng_foreign: Volatile<i64> = STATE.foreign;
        prng_calls: [u64; 2] = STATE.calls;
        prng_drew: [u64; 2] = STATE.drew;
        prng_draws: [u64; 2] = STATE.draws;
        prng_counter: u64 = STATE.counter;
        prng_word_test: Option<extern "C" fn() -> *mut u64> = STATE.word_test;
        prng_effect_key_count: c_uint = STATE.effect_key_count;
        prng_effect_tick: u64 = STATE.effect_tick;
        prng_effect_overflow: u64 = STATE.effect_overflow;
        prng_scope_test: Option<extern "C" fn() -> c_uint> = STATE.scope_test;
        prng_rows_ring: [EffectRow; 8192] = STATE.rows_ring;
        prng_rows: Volatile<i64> = STATE.rows;
        prng_trace_first: u64 = STATE.trace_first;
        prng_trace_last: u64 = STATE.trace_last;
        prng_ids_shared: u64 = STATE.ids_shared;
        prng_ids_local: u64 = STATE.ids_local;
        prng_effect_ids: EffectIds = STATE.effect_ids;
        prng_effect_original_test: Option<extern "C" fn(Opaque, Opaque, Opaque, Opaque, u64, u64, u64, u64, u64, u64) -> u64> =
            STATE.effect_original_test;
        prng_combat_original_test: Option<extern "C" fn(Opaque)> = STATE.combat_original_test;
        prng_unpicked: Volatile<i64> = STATE.unpicked;
        prng_unpicked_test: Option<extern "C" fn(Opaque) -> c_int> = STATE.unpicked_test;
    }
    functions {
        fn prng_effect_with(
            back: usize,
            a1: Opaque,
            a2: Opaque,
            a3: Opaque,
            a4: Opaque,
            a5: u64,
            a6: u64,
            a7: u64,
            a8: u64,
            a9: u64,
            a10: u64
        ) -> u64 = effects_apply::effect_apply(
            back,
            EffectArgs { pointers: [a1, a2, a3, a4], words: [a5, a6, a7, a8, a9, a10] },
        );
        fn prng_combat(player: Opaque) = combats_apply::combat_apply(player);
        fn prng_assign_seen(route: c_uint, id: u64) = ids_count::assign_count(route, id);
        fn prng_row_text(index: u64, out: *mut c_char, capacity: usize) -> c_int = {
            let mut row = Row::begin_c(out, capacity);
            status_write::row_write(index, &mut row)
        };
        fn prng_status(out: *mut c_char, capacity: usize) -> c_int = x4::c::row(out, capacity, status_write::status_write);
    }
    lua {
        lua_present_rng = lua_export::present_rng;
        lua_present_rng_trace = lua_export::present_rng_trace;
        lua_present_rng_row = lua_export::present_rng_row;
        lua_present_rng_status = lua_export::present_rng_status;
    }
    imports {
        fn actor_all_tls_rng_c() -> *mut u64 = "actor_all_tls_rng()";
        fn view_ui_scope_c() -> c_uint = "view_ui_scope()";
        fn view_ui_none_c() -> c_uint = "VIEW_UI_NONE";
        fn lockstep_seed_c(domain: u64, tick: u64, a: u64, b: u64, c: u64, d: u64) -> u64 =
            "lockstep_seed(domain, tick, a, b, c, d)";
        fn actor_all_steps_c(from: u64, to: u64) -> u32 = "actor_all_steps(from, to)";
        fn world_identity_key_c(runtime: u64, klass: &mut c_uint) -> u64 = "world_identity_key(runtime, klass)";
        fn world_key_none_c() -> c_uint = "WORLD_KEY_NONE";
        fn rid_route_shared_c() -> c_uint = "RID_ROUTE_SHARED";
        fn load_effect_depth_bump_c() = "(void)++rid_load_effect_depth";
        fn load_effect_depth_drop_c() = "(void)--rid_load_effect_depth";
        fn arm_mode_c(swap: c_uint) -> c_int = "prng_arm_mode(swap)";
        fn accept_ui_c() -> c_int = "accept_ui()";
    }
    constants {
        PRNG_ROWS = ROWS;
        PRNG_ENTRIES = ENTRIES;
        PRNG_DOMAIN = DOMAIN;
    }
    layouts {
        type prng_row_t = EffectRow {
            tick: tick, owner: owner, first_shared: first_shared, site: site, ordinal: ordinal, shared: shared,
            local: local, kind: kind, scope: scope, swapped: swapped, found: found, draws: draws
        };
        type prng_effect_ids_t = EffectIds { depth: depth, shared: shared, local: local, first: first };
    }
    c_includes {
        "determinism/random/present_rng/c_kept_entries.h";
        "determinism/random/present_rng/c_kept_shim.h";
        "determinism/random/present_rng/c_kept.h";
    }
}
