//! What the C unit sees of UI build while C code still reads it (tools/dev/rust_shell.py): the whole state under
//! its C names (the kept C parts ui_build/c_kept_*.h, ui_construct and the tests use it), the functions of part 1,
//! the Lua methods; and what part 1 asks of C: the kept parts (the batch walk, the fold, the step, a Lua record's
//! add), the claims table (ui_build/c_shared.h, C-owned), the replay's queue and families, the guard's table and
//! claims, ui_construct's arming, the pins.
use core::ffi::{c_char, c_int, c_long, c_uint};

use x4::c::*;
use x4::data::lua;
use x4::{Address, CText, Cell, Row};

use super::state::STATE;
use super::types::*;
use super::{batch_flush, claims_arm, lua_export, parts_join, refusal_note, rows_write};

/// A claim of the C table (C's `const uibuild_claim *`).
pub type ClaimRef = *const Claim;
/// No claim (C's NULL).
pub const NO_CLAIM: ClaimRef = core::ptr::null();

/// A claim as ui_build/c_shared.h lays it out (C's uibuild_claim); C owns the table.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Claim {
    /// The stock UI export's name.
    pub name: CText,
    /// Its family bit.
    pub family: c_uint,
    /// Its argument spec letters.
    pub spec: CText,
    /// What it answers.
    pub ret: u8,
    /// The menu's predicted answer.
    pub pred: u8,
    /// Which slots may use it.
    pub slots: u8,
    /// The argument that decides an inventory claim.
    pub arg: u8,
    /// The claim whose nonzero answer it runs after, NULL none.
    pub after: CText,
}

/// The claims of C's table (an array length by its C name).
const UIBUILD_CLAIMS: usize = CLAIMS;
/// The guard's table size.
const UIGUARD_MAX: usize = GUARD_MAX;
/// A slot's faction ID with its zero.
const UIBUILD_FACTION_ID_BYTES: usize = FACTION_ID_BYTES;
/// The player slots.
const PILOT_SLOTS: usize = SLOTS;
/// The refusals' ring.
const UIBUILD_RING: usize = RING;
/// The largest batch.
const UIBUILD_BATCH_MAX: usize = BATCH_MAX;
/// The most records of one batch.
const UIBUILD_RECORDS_MAX: usize = RECORDS_MAX;
/// The most string literals of one batch.
const UIBUILD_STRINGS_MAX: usize = STRINGS_MAX;
/// The reader's arena.
const UIBUILD_ARENA_BYTES: usize = ARENA_BYTES;
/// UIBUILD_PLOT_SIZE as the facts have it.
const PLOT_SIZE: u32 = lua::proposed::function::GET_BUILD_PLOT_SIZE.rva;
/// UIBUILD_PLOT_CENTER as the facts have it.
const PLOT_CENTER: u32 = lua::proposed::function::GET_BUILD_PLOT_CENTER_OFFSET.rva;

/// The text in a static text buffer of the module, as C's `const char *` sees it.
pub fn buffer_text<const N: usize>(buffer: &Cell<[u8; N]>) -> CText {
    CText::from_c(buffer.as_ptr().cast::<c_char>())
}

/// `body` with the caller's `why` (C's `const char **`): read when there is one, written back only when changed
/// (C writes only on those paths; a NULL `why` written faults as C's).
fn with_why<R>(why: *mut *const c_char, body: impl FnOnce(&mut CText) -> R) -> R {
    let before = refer(why.cast_const()).copied().unwrap_or(core::ptr::null());
    let mut text = CText::from_c(before);
    let answer = body(&mut text);
    if text.as_ptr() != before {
        put(why, text.as_ptr());
    }
    answer
}

/// `n` bytes at `data` (a part, from the replay or a test).
fn bytes_of<'a>(data: *const u8, n: c_uint) -> &'a [u8] {
    if n == 0 { &[] } else { refer_slice(data, n as usize) }
}

/// A part into the replay's queue as UIBUILD_OP_PART: nonzero when it was queued.
pub fn push_part(part: &[u8]) -> c_int {
    push_part_c(part.as_ptr(), part.len() as u32)
}

/// The kept walk of slot index `slot`'s whole batch: nonzero when well-formed, else `why`.
pub fn batch_ok(slot: usize, why: &mut CText) -> c_int {
    let mut raw = why.as_ptr();
    let answer = batch_ok_c(slot as u32, &mut raw);
    *why = CText::from_c(raw);
    answer
}

/// The FNV fold of slot index `slot`'s batch bytes from `seed` (pilot_stock's pstk_fnv).
pub fn batch_hash(slot: usize, seed: u64) -> u64 {
    batch_hash_c(slot as u32, seed)
}

/// A record's answer into slot index `slot`'s batch hash (the kept uibuild_fold).
pub fn fold(slot: usize, result: u64, ran: u32) {
    fold_c(slot as u32, result, ran);
}

/// Hex `text` into `out`: the byte count, None when it is not hex or too long.
pub fn unhex(text: &[u8], out: &mut [u8]) -> Option<u32> {
    let mut n = 0u32;
    let ok = unhex_c(text.as_ptr(), text.len(), out.as_mut_ptr(), out.len() as u32, &mut n);
    if ok != 0 { Some(n) } else { None }
}

/// Hex `text` into the Lua record buffer: the byte count, None when it is not hex or too long.
pub fn unhex_record(text: &[u8]) -> Option<u32> {
    STATE.lua_record.with_mut(|out| unhex(text, out))
}

/// Lua record `id` of the record buffer's first `n` bytes into the open batch (the kept uibuild_add_lua): nonzero
/// when in, else `why`.
pub fn add_lua(id: u32, n: u32, scoped: bool, why: &mut CText) -> c_int {
    let mut raw = why.as_ptr();
    let data = STATE.lua_record.as_ptr().cast::<u8>().cast_const();
    let answer = add_lua_c(id, data, n, flag(scoped), &mut raw);
    *why = CText::from_c(raw);
    answer
}

/// The kept step's answer.
pub struct Step {
    /// 1 ran or skipped, 2 a Lua record, 0 done, -1 stopped.
    pub answer: c_int,
    /// The Lua record's ID.
    pub lua: c_uint,
    /// The Lua record's bytes.
    pub payload: Address,
    /// Their count.
    pub length: c_uint,
    /// Why it stopped.
    pub why: CText,
    /// 1: the Lua core runs the record in the slot's faction scope.
    pub scope: c_int,
}

impl Step {
    /// Not asked (C's initial values).
    pub fn stopped() -> Step {
        Step {
            answer: -1,
            lua: 0,
            payload: Address::NULL,
            length: 0,
            why: CText::of(c"ui_build_step"),
            scope: 0,
        }
    }
}

/// The next record of slot `slot`'s ready batch (the kept uibuild_step), its row into `what`.
pub fn step(slot: u32, tick: u64, what: &mut [u8; 128]) -> Step {
    let mut step = Step::stopped();
    let mut why = step.why.as_ptr();
    let mut payload: *const u8 = core::ptr::null();
    step.answer = step_c(
        slot,
        tick,
        what.as_mut_ptr().cast::<c_char>(),
        what.len(),
        &mut step.lua,
        &mut payload,
        &mut step.length,
        &mut why,
        &mut step.scope,
    );
    step.why = CText::from_c(why);
    step.payload = Address::new(payload as usize);
    step
}

/// `length` bytes at `payload` in hex (pilot_hex) in the step's hex buffer (C's static buffer: valid until the
/// next step).
pub fn hex_of(payload: Address, length: c_uint) -> &'static [u8] {
    let hex = STATE.lua_hex.as_ptr().cast::<u8>();
    hex_c(payload, length, hex.cast::<c_char>());
    refer_slice(hex.cast_const(), 2 * length as usize)
}

/// A scripted plan of `spec` for station `runtime` (ui_construct): nonzero when captured, else `why`.
pub fn script_plan(runtime: u64, spec: &[u8], why: &mut CText) -> c_int {
    let mut raw = why.as_ptr();
    let answer = script_plan_c(runtime, spec.as_ptr(), &mut raw);
    *why = CText::from_c(raw);
    answer
}

/// The planned sequence's entry count (ui_construct's uicons_entries).
pub fn entry_count(planned: Address) -> usize {
    let mut count = 0usize;
    entries_c(planned, &mut count);
    count
}

x4::c_api! {
    module "presentation/ui/menus/ui_build" prefix x4ubld;
    state {
        uibuild_armed: c_int = STATE.armed;
        uibuild_factions: c_int = STATE.factions;
        uibuild_arm_why: CText = STATE.arm_why;
        uibuild_guard_of: [u16; UIBUILD_CLAIMS] = STATE.guard_of;
        uibuild_claim_at: [*const Claim; UIGUARD_MAX] = STATE.claim_at;
        uibuild_faction_id: [[c_char; UIBUILD_FACTION_ID_BYTES]; PILOT_SLOTS] = STATE.faction_id;
        uibuild_fn: Fns = STATE.fns;
        uibuild_ring: [Refusal; UIBUILD_RING] = STATE.ring;
        uibuild_ring_head: c_uint = STATE.ring_head;
        uibuild_ring_tail: c_uint = STATE.ring_tail;
        uibuild_captured: Volatile<i64> = STATE.captured;
        uibuild_refused: Volatile<i64> = STATE.refused;
        uibuild_batches_out: Volatile<i64> = STATE.batches_out;
        uibuild_parts_out: Volatile<i64> = STATE.parts_out;
        uibuild_dropped: Volatile<i64> = STATE.dropped;
        uibuild_parts_in: Volatile<i64> = STATE.parts_in;
        uibuild_torn: Volatile<i64> = STATE.torn;
        uibuild_batches_in: Volatile<i64> = STATE.batches_in;
        uibuild_records_ran: Volatile<i64> = STATE.records_ran;
        uibuild_records_skipped: Volatile<i64> = STATE.records_skipped;
        uibuild_lua_records: Volatile<i64> = STATE.lua_records;
        uibuild_checks: Volatile<i64> = STATE.checks;
        uicons_captured: Volatile<i64> = STATE.plan_captured;
        uicons_refused: Volatile<i64> = STATE.plan_refused;
        uicons_ran: Volatile<i64> = STATE.plan_ran;
        uicons_valid: Volatile<i64> = STATE.plan_valid;
        uicons_skipped: Volatile<i64> = STATE.plan_skipped;
        uicons_cid_rewound: Volatile<i64> = STATE.plan_ids_rewound;
        uicons_cid_rewinds: Volatile<i64> = STATE.plan_ids_rewinds;
        uicons_last_why: CText = STATE.plan_last_why;
        uibuild_own_scopes: Volatile<i64> = STATE.own_scopes;
        uibuild_open: [u8; UIBUILD_BATCH_MAX] = STATE.open;
        uibuild_open_length: c_uint = STATE.open_length;
        uibuild_open_records: c_uint = STATE.open_records;
        uibuild_open_strings: c_uint = STATE.open_strings;
        uibuild_open_claim: [u8; UIBUILD_RECORDS_MAX] = STATE.open_claim;
        uibuild_open_string_at: [c_uint; UIBUILD_STRINGS_MAX] = STATE.open_string_at;
        uibuild_open_pool: [c_char; UIBUILD_BATCH_MAX] = STATE.open_pool;
        uibuild_open_pool_length: c_uint = STATE.open_pool_length;
        uibuild_seq: u8 = STATE.seq;
        uibuild_flushing: c_int = STATE.flushing;
        uibuild_record_buffer: [u8; UIBUILD_BATCH_MAX] = STATE.record_buffer;
        uibuild_record_pool: [c_char; UIBUILD_BATCH_MAX] = STATE.record_pool;
        uibuild_tokens: [u64; UIBUILD_RECORDS_MAX] = STATE.tokens;
        uibuild_own_enter: Option<extern "C" fn(c_uint) -> c_int> = STATE.own_enter;
        uibuild_own_leave: Option<extern "C" fn(c_uint) -> c_int> = STATE.own_leave;
        uibuild_rx_slot: [Rx; PILOT_SLOTS] = STATE.rx;
        uibuild_frame_tick: u64 = STATE.frame_tick;
        uibuild_frame_hash: u64 = STATE.frame_hash;
        uibuild_frame_batches: c_uint = STATE.frame_batches;
        uibuild_arena: [u8; UIBUILD_ARENA_BYTES] = STATE.arena.0;
        uibuild_arena_used: c_uint = STATE.arena_used;
        uicons_cid_on: c_int = STATE.cid_on;
        uicons_ready: c_int = STATE.construct_ready;
    }
    functions {
        fn uibuild_note(what: *const c_char, why: *const c_char) =
            refusal_note::note(CText::from_c(what), CText::from_c(why));
        fn uibuild_flush(reason: *const c_char) -> c_int = {
            let _ = reason;
            flag(batch_flush::flush())
        };
        fn uibuild_before_push(op: c_uint) = batch_flush::before_push(op);
        fn uibuild_event_ok(slot: c_uint, op: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int = {
            let _ = slot;
            with_why(why, |why| flag(parts_join::event_ok(op, bytes_of(data, n), why)))
        };
        fn uibuild_part(slot: c_uint, data: *const u8, n: c_uint, why: *mut *const c_char) -> c_int =
            with_why(why, |why| match parts_join::part(slot, bytes_of(data, n), why) {
                parts_join::Part::Whole => 1,
                parts_join::Part::More => 0,
                parts_join::Part::Torn => -1,
                parts_join::Part::Stop => -2,
            });
        fn uibuild_lua_done(slot: c_uint, ok: c_int) -> c_int = flag(parts_join::lua_done(slot, ok != 0));
        fn uibuild_frame_text(tick: u64, out: *mut c_char, capacity: usize) -> c_int =
            rows_write::frame_text(&mut Row::begin_c(out, capacity), tick);
        fn uibuild_refusals_text(out: *mut c_char, capacity: usize) -> c_int =
            rows_write::refusals_text(slice_mut(out.cast::<u8>(), capacity));
        fn uibuild_status(out: *mut c_char, capacity: usize) -> c_int =
            rows_write::status(&mut Row::begin_c(out, capacity));
        fn uibuild_pins() -> c_int = flag(claims_arm::pins());
        fn uibuild_arm_using(factions: c_int) -> c_int = claims_arm::arm_using(factions);
        fn uibuild_faction_ids(csv: *const c_char) -> c_int = flag(claims_arm::faction_ids(cstr(csv)));
    }
    lua {
        lua_ui_build = lua_export::ui_build;
        lua_ui_build_add = lua_export::ui_build_add;
        lua_ui_build_flush = lua_export::ui_build_flush;
        lua_ui_build_part = lua_export::ui_build_part;
        lua_ui_build_step = lua_export::ui_build_step;
        lua_ui_build_lua_done = lua_export::ui_build_lua_done;
        lua_ui_build_plan = lua_export::ui_build_plan;
        lua_ui_build_planned = lua_export::ui_build_planned;
        lua_ui_build_frame = lua_export::ui_build_frame;
        lua_ui_build_status = lua_export::ui_build_status;
        lua_ui_build_refusals = lua_export::ui_build_refusals;
    }
    imports {
        fn accept_ui() -> c_int = "accept_ui()";
        fn ui_thread() -> u32 = "(uint32_t)ui_thread";
        fn tick() -> u64 = "(uint64_t)stats.issued";
        fn families() -> u32 = "(uint32_t)uirep_families";
        fn replay_armed() -> c_int = "uirep_armed";
        fn replaying() -> c_long = "InterlockedCompareExchange(&uirep_replaying, 0, 0)";
        fn queue_room() -> u32 = "(uint32_t)(UIREP_QUEUE - uirep_queue_count)";
        fn push_part_c(data: *const u8, n: u32) -> c_int = "uirep_push(UIBUILD_OP_PART, data, n)";
        fn async_fail(why: CText) = "uirep_async_fail(why)";
        fn component_of(runtime: u64) -> Address = "(unsigned char *)uirep_component(runtime)";
        fn guard_armed() -> c_int = "uiguard_armed";
        fn guard_installed() -> c_int = "uiguard_installed";
        fn guard_count() -> u32 = "(uint32_t)uiguard_count";
        fn guard_entry_names(index: u32, claim: u32) -> c_int = "(int)(uiguard_tab[index].kind == UIGUARD_FFI && !strcmp(uiguard_tab[index].name, uibuild_claims[claim].name))";
        fn unclaim_all() = "uiguard_unclaim(uibuild_claim_decide)";
        fn claim_guard(index: u32) -> c_int = "uiguard_claim(index, uibuild_claim_decide)";
        fn claim_why() -> CText = "uiguard_claim_why";
        fn claim_name(claim: u32) -> CText = "uibuild_claims[claim].name";
        fn claim_family(claim: u32) -> u32 = "(uint32_t)uibuild_claims[claim].family";
        fn claim_entry(claim: u32) -> *const Claim = "&uibuild_claims[claim]";
        fn is_plan_claim(what: CText) -> c_int = "!strcmp(what, UIBUILD_PLAN_CLAIM)";
        fn pin_count() -> u32 = "(uint32_t)UIBUILD_PINS";
        fn pin_holds(i: u32) -> c_int = "hash_ok(X4P(uibuild_pin_table[i].rva), uibuild_pin_table[i].size, uibuild_pin_table[i].sha)";
        fn pin_rva(i: u32) -> u32 = "uibuild_pin_table[i].rva";
        fn set_pin_failed(rva: u32) = "(void)(pin_failed_rva = rva)";
        fn pin_failed() -> u32 = "(uint32_t)pin_failed_rva";
        fn construct_pins() -> c_int = "uicons_pins()";
        fn construct_bind() = "uicons_bind_image()";
        fn construct_reset() = "uicons_reset()";
        fn cid_counter() -> u64 = "(uint64_t)*uicons_cid_counter()";
        fn is_container(object: Address) -> c_int = "uicons_is(object, UICONS_IS_CLASS_SLOT, UICONS_CLASS_CONTAINER)";
        fn planned(object: Address) -> Address = "(unsigned char *)uicons_planned(object)";
        fn entries_c(planned: Address, count: *mut usize) = "(void)uicons_entries(planned, count)";
        fn fingerprint(planned: Address) -> u64 = "uicons_fingerprint(planned)";
        fn script_plan_c(runtime: u64, spec: *const u8, why: *mut *const c_char) -> c_int = "uicons_script_plan(runtime, (const char *)spec, why)";
        fn unhex_c(text: *const u8, length: usize, out: *mut u8, capacity: u32, n: *mut u32) -> c_int = "pstk_unhex((const char *)text, length, out, capacity, n)";
        fn hex_c(data: Address, n: u32, out: *mut c_char) = "pilot_hex(data, n, out)";
        fn batch_ok_c(slot: u32, why: *mut *const c_char) -> c_int = "uibuild_batch_ok(&uibuild_rx_slot[slot], why)";
        fn batch_hash_c(slot: u32, seed: u64) -> u64 = "pstk_fnv(uibuild_rx_slot[slot].buf, uibuild_rx_slot[slot].length, seed)";
        fn fold_c(slot: u32, result: u64, ran: u32) = "uibuild_fold(&uibuild_rx_slot[slot], result, ran)";
        fn add_lua_c(id: u32, data: *const u8, n: u32, scoped: c_int, why: *mut *const c_char) -> c_int = "uibuild_add_lua(id, data, n, scoped, why)";
        fn step_c(slot: u32, tick: u64, what: *mut c_char, capacity: usize, lua: *mut c_uint, payload: *mut *const u8, length: *mut c_uint, why: *mut *const c_char, scope: *mut c_int) -> c_int = "uibuild_step(slot, tick, what, capacity, lua, payload, length, why, scope)";
    }
    constants {
        UIBUILD_PART_HEAD = PART_HEAD;
        UIREP_EVENT_FIT = EVENT_FIT;
        UIREP_EVENT_MAX = EVENT_MAX;
        UIBUILD_PART_DATA = PART_DATA;
        UIBUILD_PARTS_MAX = PARTS_MAX;
        UIBUILD_BATCH_MAX = BATCH_MAX;
        UIBUILD_VERSION = VERSION;
        UIBUILD_HEAD = HEAD;
        UIBUILD_RECORDS_MAX = RECORDS_MAX;
        UIBUILD_STRINGS_MAX = STRINGS_MAX;
        UIBUILD_RING = RING;
        UIBUILD_LUA_MAX = LUA_MAX;
        UIBUILD_FACTION_ID = FACTION_ID;
        UIBUILD_FACTION_ID_BYTES = FACTION_ID_BYTES;
        UIBUILD_ARENA_BYTES = ARENA_BYTES;
        UIBUILD_CLAIMS = CLAIMS;
        PILOT_SLOTS = SLOTS;
        UIGUARD_MAX = GUARD_MAX;
        UIREP_QUEUE = QUEUE;
        UIBUILD_OP_PART = OP_PART;
        UIREP_FAMILY_BUILD = FAMILY_BUILD;
        UIREP_FAMILY_ASSETS = FAMILY_ASSETS;
        UIBUILD_FAMILIES = FAMILIES;
        UIBUILD_RX_IDLE = RX_IDLE;
        UIBUILD_RX_PARTS = RX_PARTS;
        UIBUILD_RX_READY = RX_READY;
        UIBUILD_RX_LUA = RX_LUA;
        UIBUILD_PLOT_SIZE = PLOT_SIZE;
        UIBUILD_PLOT_CENTER = PLOT_CENTER;
    }
    layouts {
        type uibuild_fns = Fns { entry: entry, plot_size: plot_size, plot_center: plot_center };
        type uibuild_refusal = Refusal { tick: tick, what: what, why: why };
        type uibuild_rx = Rx {
            state: state, seq: seq, count: count, next: next, length: length, buf: buf, at: at, record: record,
            records: records, results: results, ran: ran, strings: strings, string_at: string_at, pool: pool,
            pool_length: pool_length, hash: hash,
        };
        type uibuild_claim = Claim {
            name: name, family: family, spec: spec, ret: ret, pred: pred, slots: slots, arg: arg, after: after,
        };
    }
    c_includes {
        // Kept C parts, in the C's order: the codec, the capture and the apply (ported in parts 2 and 3).
        "presentation/ui/menus/ui_build/c_kept_writer.h";
        "presentation/ui/menus/ui_build/c_kept_capture.h";
        "presentation/ui/menus/ui_build/c_kept_decide.h";
        "presentation/ui/menus/ui_build/c_kept_reader.h";
        "presentation/ui/menus/ui_build/c_kept_decode.h";
        "presentation/ui/menus/ui_build/c_kept_check.h";
        "presentation/ui/menus/ui_build/c_kept_apply.h";
    }
}
