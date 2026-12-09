//! What the C unit sees of the hit claims while C code still reads them (tools/dev/rust_shell.py).
use core::ffi::c_char;

use x4::c::{c_int, flag, get, put, refer, slice, slice_mut};

use super::state::{RESULT_NAMES, STATE};
use super::{claims_encode, claims_resolve, claims_stage, hits_measure, sections_encode, types};
use types::{
    CLAIM_BYTES, CLAIMS_MAX, Claim, Outcome, Policy, Projectile, Section, SectionBytes, Sections, Staged,
    Target, World,
};

/// C's `input_sections`: a pointer and a length per section kind.
#[repr(C)]
pub struct CSections {
    /// The pilot section in the blob, or NULL.
    pub pilot: *const u8,
    /// The hits section in the blob, or NULL.
    pub hits: *const u8,
    /// The orders section in the blob, or NULL.
    pub orders: *const u8,
    /// The octree section in the blob, or NULL.
    pub octree: *const u8,
    /// The stock section in the blob, or NULL.
    pub stock: *const u8,
    /// The ui section in the blob, or NULL.
    pub ui: *const u8,
    /// The ffi section in the blob, or NULL.
    pub ffi: *const u8,
    /// The hybrid section in the blob, or NULL.
    pub hybrid: *const u8,
    /// The join section in the blob, or NULL.
    pub join: *const u8,
    /// The chat section in the blob, or NULL.
    pub chat: *const u8,
    /// The navmesh section in the blob, or NULL.
    pub navmesh: *const u8,
    /// The save section in the blob, or NULL.
    pub save: *const u8,
    /// The mapview section in the blob, or NULL.
    pub mapview: *const u8,
    /// Length of the pilot section in bytes, 0 when absent.
    pub pilot_len: u32,
    /// Length of the hits section in bytes, 0 when absent.
    pub hits_len: u32,
    /// Length of the orders section in bytes, 0 when absent.
    pub orders_len: u32,
    /// Length of the octree section in bytes, 0 when absent.
    pub octree_len: u32,
    /// Length of the stock section in bytes, 0 when absent.
    pub stock_len: u32,
    /// Length of the ui section in bytes, 0 when absent.
    pub ui_len: u32,
    /// Length of the ffi section in bytes, 0 when absent.
    pub ffi_len: u32,
    /// Length of the hybrid section in bytes, 0 when absent.
    pub hybrid_len: u32,
    /// Length of the join section in bytes, 0 when absent.
    pub join_len: u32,
    /// Length of the chat section in bytes, 0 when absent.
    pub chat_len: u32,
    /// Length of the navmesh section in bytes, 0 when absent.
    pub navmesh_len: u32,
    /// Length of the save section in bytes, 0 when absent.
    pub save_len: u32,
    /// Length of the mapview section in bytes, 0 when absent.
    pub mapview_len: u32,
    /// C's tail padding, always 0.
    pub pad_after_lengths: [u8; 4],
}

/// The pointer of a decoded section: into the blob, or NULL when absent.
fn at(blob: *const u8, section: Section) -> *const u8 {
    if section.present() { blob.wrapping_add(section.at as usize) } else { core::ptr::null() }
}

/// C's `input_sections` for the sections found in `blob`.
fn c_sections(blob: *const u8, s: &Sections) -> CSections {
    CSections {
        pilot: at(blob, s.pilot),
        hits: at(blob, s.hits),
        orders: at(blob, s.orders),
        octree: at(blob, s.octree),
        stock: at(blob, s.stock),
        ui: at(blob, s.ui),
        ffi: at(blob, s.ffi),
        hybrid: at(blob, s.hybrid),
        join: at(blob, s.join),
        chat: at(blob, s.chat),
        navmesh: at(blob, s.navmesh),
        save: at(blob, s.save),
        mapview: at(blob, s.mapview),
        pilot_len: s.pilot.len,
        hits_len: s.hits.len,
        orders_len: s.orders.len,
        octree_len: s.octree.len,
        stock_len: s.stock.len,
        ui_len: s.ui.len,
        ffi_len: s.ffi.len,
        hybrid_len: s.hybrid.len,
        join_len: s.join.len,
        chat_len: s.chat.len,
        navmesh_len: s.navmesh.len,
        save_len: s.save.len,
        mapview_len: s.mapview.len,
        pad_after_lengths: [0; 4],
    }
}

/// The sections C hands to encode, as byte slices.
fn section_bytes<'a>(c: &'a CSections) -> SectionBytes<'a> {
    SectionBytes {
        pilot: slice(c.pilot, c.pilot_len as usize),
        hits: slice(c.hits, c.hits_len as usize),
        orders: slice(c.orders, c.orders_len as usize),
        octree: slice(c.octree, c.octree_len as usize),
        stock: slice(c.stock, c.stock_len as usize),
        ui: slice(c.ui, c.ui_len as usize),
        ffi: slice(c.ffi, c.ffi_len as usize),
        hybrid: slice(c.hybrid, c.hybrid_len as usize),
        join: slice(c.join, c.join_len as usize),
        chat: slice(c.chat, c.chat_len as usize),
        navmesh: slice(c.navmesh, c.navmesh_len as usize),
        save: slice(c.save, c.save_len as usize),
        mapview: slice(c.mapview, c.mapview_len as usize),
    }
}

x4::c_api! {
    module "determinism/physics/hit_claims" prefix x4hitc;
    state {
        hit_result_names: [*const c_char; 13] = RESULT_NAMES;
        hit_consumed: [u64; 4096] = STATE.consumed;
        hit_consumed_count: u32 = STATE.consumed_count;
        hit_stage_ring: [[Staged; 64]; 64] = STATE.stage_ring;
        hit_stage_tick: [u64; 64] = STATE.stage_tick;
        hit_stage_count: [u32; 64] = STATE.stage_count;
        hit_counts: [u64; 13] = STATE.counts;
        hit_receipt_total: u64 = STATE.receipt_total;
        hit_stage_overflow: u64 = STATE.stage_overflow;
    }
    functions {
        fn input_mux_decode(b: *const u8, n: usize, out: *mut CSections, why: *mut *const c_char) -> c_int = {
            let mut sections = Sections::default();
            let decoded = sections_encode::mux_decode(slice(b, n), &mut sections);
            put(out, c_sections(b, &sections));
            put(why, decoded.why.as_ptr());
            flag(decoded.ok)
        };
        fn input_mux_encode(input: *const CSections, out: *mut u8, capacity: usize) -> usize = {
            let sections = refer(input).expect("input_mux_encode sections");
            sections_encode::mux_encode(&section_bytes(sections), slice_mut(out, capacity))
        };
        fn hit_projectile_key(tick: u64, shooter: u64, weapon: u32, ordinal: u32) -> u64 =
            claims_encode::projectile_key(tick, shooter, weapon, ordinal);
        fn hit_claim_encode(claim: *const Claim, out: *mut u8) = {
            let mut bytes = [0u8; CLAIM_BYTES];
            claims_encode::claim_encode(refer(claim).expect("hit_claim_encode claim"), &mut bytes);
            put(out.cast::<[u8; CLAIM_BYTES]>(), bytes);
        };
        fn hit_claim_decode(bytes: *const u8, claim: *mut Claim) -> c_int = {
            let mut decoded = Claim::default();
            let ok = claims_encode::claim_decode(&get(bytes.cast::<[u8; CLAIM_BYTES]>()), &mut decoded);
            put(claim, decoded);
            flag(ok)
        };
        fn hit_payload_encode(claims: *const Claim, count: u32, out: *mut u8, capacity: usize) -> usize =
            claims_encode::payload_encode(slice(claims, count as usize), slice_mut(out, capacity));
        fn hit_payload_decode(section: *const u8, length: u32, claims: *mut Claim, count: *mut u32) -> c_int = {
            match claims_encode::payload_decode(slice(section, length as usize), slice_mut(claims, CLAIMS_MAX)) {
                Some(n) => {
                    put(count, n);
                    1
                }
                None => 0,
            }
        };
        fn hit_stage(slot: u32, claims: *const Claim, count: u32, r: u64, delay: u32, lookahead: u32) -> u32 =
            claims_stage::stage(slot, slice(claims, count as usize), r, delay, lookahead);
        fn hit_resolve(
            world: *const World, t: u64, slots: u32, delay: u32, lookahead: u32, policy: c_int, out: *mut Outcome,
            capacity: u32, receipt: *mut u64
        ) -> u32 = {
            let (written, fold) = claims_resolve::claims_resolve(
                refer(world).expect("hit_resolve world"),
                t, slots, delay, lookahead, Policy(policy),
                slice_mut(out, capacity as usize),
            );
            put(receipt, fold);
            written
        };
        fn hit_reset() = claims_resolve::reset();
        fn hit_was_consumed(key: u64) -> c_int = flag(claims_stage::was_consumed(key));
        fn hit_defer_ticks(lookahead: u32) -> u32 = claims_resolve::defer_ticks(lookahead);
        fn hit_world_point(target: *const Target, point: *const i16, out: *mut i64) = {
            let world = hits_measure::world_point(refer(target).expect("hit_world_point target"), &get(point.cast::<[i16; 3]>()));
            put(out.cast::<[i64; 3]>(), world);
        };
        fn hit_within(a: *const i64, b: *const i64, bound: i64) -> c_int =
            flag(hits_measure::within(&get(a.cast::<[i64; 3]>()), &get(b.cast::<[i64; 3]>()), bound));
    }
    imports {
        fn lockstep_seed(domain: u64, tick: u64, actor: u64, stream: u64, ordinal: u64, detail: u64) -> u64 =
            "lockstep_seed(domain, tick, actor, stream, ordinal, detail)";
    }
    constants {
        INPUT_MUX_TAG = types::MUX_TAG;
        INPUT_MUX_VERSION = types::MUX_VERSION;
        INPUT_MUX_MAX = types::MUX_MAX_BYTES;
        INPUT_KIND_PILOT = types::KIND_PILOT;
        INPUT_KIND_CHAT = types::KIND_CHAT;
        INPUT_CHAT_VERSION = types::CHAT_VERSION;
        INPUT_KIND_HITS = types::KIND_HITS;
        INPUT_KIND_JOIN = types::KIND_JOIN;
        INPUT_JOIN_VERSION = types::JOIN_VERSION;
        INPUT_KIND_SAVE = types::KIND_SAVE;
        INPUT_SAVE_VERSION = types::SAVE_VERSION;
        INPUT_SAVE_BYTES = types::SAVE_BYTES;
        INPUT_KIND_NAVMESH = types::KIND_NAVMESH;
        INPUT_NAVMESH_BYTES = types::NAVMESH_BYTES;
        INPUT_KIND_OCTREE = types::KIND_OCTREE;
        INPUT_OCTREE_BYTES = types::OCTREE_BYTES;
        INPUT_KIND_ORDERS = types::KIND_ORDERS;
        INPUT_KIND_STOCK = types::KIND_STOCK;
        INPUT_STOCK_VERSION = types::STOCK_VERSION;
        INPUT_KIND_UI = types::KIND_UI;
        INPUT_UI_VERSION = types::UI_VERSION;
        INPUT_KIND_FFI = types::KIND_FFI;
        INPUT_FFI_VERSION = types::FFI_VERSION;
        INPUT_KIND_HYBRID = types::KIND_HYBRID;
        INPUT_HYBRID_VERSION = types::HYBRID_VERSION;
        INPUT_KIND_MAPVIEW = types::KIND_MAPVIEW;
        INPUT_MAPVIEW_VERSION = types::MAPVIEW_VERSION;
        INPUT_MAPVIEW_OP = types::MAPVIEW_OP_BYTES;
        INPUT_MAPVIEW_MAX = types::MAPVIEW_MAX_BYTES;
        PILOT_RECORD_BYTES = types::PILOT_RECORD_BYTES;
        PILOT_RECORD_VERSION = types::PILOT_RECORD_VERSION;
        HIT_CLAIM_BYTES = types::CLAIM_BYTES;
        HIT_CLAIM_VERSION = types::CLAIM_VERSION;
        HIT_CLAIMS_MAX = types::CLAIMS_MAX;
        HIT_INCOMING = types::INCOMING;
        HIT_OUTGOING = types::OUTGOING;
        HIT_WINDOW = types::WINDOW_TICKS;
        HIT_RING = types::RING;
        HIT_SLOTS = types::SLOTS;
        HIT_STAGED_MAX = types::STAGED_MAX;
        HIT_CONSUMED_CAP = types::CONSUMED_CAP;
        HIT_POINT_UNIT_MM = types::POINT_UNIT_MM;
        HIT_TOLERANCE_MM = types::TOLERANCE_MM;
        HIT_POINT_MARGIN_MM = types::POINT_MARGIN_MM;
        HIT_DEFER_TICKS = types::DEFER_TICKS;
        HIT_STAGED_DEFERRED = types::STAGED_DEFERRED;
        HIT_DOMAIN = types::DOMAIN;
        HIT_PROJECTILE_DOMAIN = types::PROJECTILE_DOMAIN;
        HIT_POLICY_SHOOTER = types::Policy::SHOOTER.0;
        HIT_POLICY_VICTIM = types::Policy::VICTIM.0;
        HIT_POLICY_FIRST = types::Policy::FIRST.0;
        HIT_RESULTS = types::RESULTS;
    }
    layouts {
        type input_sections = CSections { pilot: pilot, hits: hits, orders: orders, octree: octree, stock: stock, ui: ui, ffi: ffi, hybrid: hybrid, join: join, chat: chat, navmesh: navmesh, save: save, mapview: mapview, pilot_len: pilot_len, hits_len: hits_len, orders_len: orders_len, octree_len: octree_len, stock_len: stock_len, ui_len: ui_len, ffi_len: ffi_len, hybrid_len: hybrid_len, join_len: join_len, chat_len: chat_len, navmesh_len: navmesh_len, save_len: save_len, mapview_len: mapview_len };
        type hit_claim = Claim { kind: kind, flags: flags, observe16: observe16, projectile: projectile, target: target, point: point };
        type hit_staged = Staged { claim: claim, observe: observe, apply: apply, slot: slot, index: index };
        type hit_projectile = Projectile { shooter: shooter, position: position, velocity: velocity };
        type hit_target = Target { position: position, velocity: velocity, radius: radius, rows: rows };
        type hit_world = World { context: context, projectile: projectile, target: target, slot_ship: slot_ship, apply: apply };
        type hit_outcome = Outcome { projectile: projectile, target: target, receipt: receipt, slot: slot, index: index, result: result };
    }
}
