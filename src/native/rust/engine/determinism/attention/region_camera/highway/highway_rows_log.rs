//! highway_rows (C's rc_hw_param, rc_hw_note, rc_hw_offset (stub 36), rc_hw_set (stubs 37, 38), rc_hw_row,
//! rc_hw_rows_arm): the highway spline parameter's inputs (GetOffset of the camera relative to the highway) and its
//! settings pass to X4 unchanged; inside the armed tick window each is noted (the parameter before, the answer's or
//! setting's bits, the highway's attention and world key, the thread's class) into a ring of 65,536 rows. Diagnostic
//! only: a row is written without a lock (a reader may see a row being written, as in C); its place is taken by one
//! interlocked increment. X4's simulation threads and the frame thread; the highway is live in the native caller
//! (plain loads, as C).
use core::ffi::{c_int, c_uint};

use x4::c::Opaque;
use x4::data::{component, highway};
use x4::{Address, Ordering, Row, gate};

use super::super::c_api::{WORLD_KEY_NONE, armed_groups, call_hw_offset, call_hw_set, stub_count, world_key};
use super::super::shape::thread_class_get::thread_class;
use super::super::state::STATE;
use super::super::types::{HWROW_CALL, HWROW_RING, row_group};

/// The site names of the rows (offset, move, frame).
const SITES: [&str; 3] = ["offset", "move", "frame"];
/// The longest window of rows an arm takes (ticks).
const MAX_TICKS: c_uint = 3600;
/// The latest first tick an arm takes.
const MAX_FROM: c_uint = 1_000_000;

/// One highway row (C's rc_hw_row_t).
#[derive(Clone, Copy, Default)]
pub struct HwRow {
    /// The tick of the note (stats.issued).
    pub tick: u64,
    /// The highway's world identity key (0 unmapped).
    pub key: u64,
    /// 0 offset, 1 move, 2 frame.
    pub site: u32,
    /// The highway's attention.
    pub attention: u32,
    /// The spline parameter's bits before the call.
    pub before: u32,
    /// The answer's bits (offset) or the setting's and the spline position's (move, frame).
    pub v: [u32; 4],
    /// The noting thread's class.
    pub mover: u8,
}

impl HwRow {
    /// An empty row (the ring's start).
    pub const ZERO: HwRow = HwRow { tick: 0, key: 0, site: 0, attention: 0, before: 0, v: [0; 4], mover: 0 };
}

/// The highway's spline parameter as bits (0 for a NULL highway).
pub fn param(highway: Address) -> u32 {
    if highway.is_null() { 0 } else { highway.offset(highway::SPLINE_PARAMETER).load_plain::<u32>() }
}

/// A row for `site` of `highway`, inside the armed tick window only.
pub fn note(site: u32, highway: Address, before: u32, v: [u32; 4]) {
    let tick = gate::tick();
    let from = STATE.hw_from.get();
    if from == 0 || tick < from || tick > STATE.hw_to.get() || highway.is_null() {
        return;
    }
    let mover = thread_class() as u8;
    let attention = highway.offset(component::ATTENTION.offset).load_plain::<u32>();
    let runtime = highway.offset(component::RUNTIME_ID.offset).load_plain::<u64>();
    let mut class = WORLD_KEY_NONE;
    let key = if runtime != 0 { world_key(runtime, &mut class) } else { 0 };
    let row = HwRow { tick, key, site, attention, before, v, mover };
    let index = STATE.hw_rows.fetch_add(1, Ordering::SeqCst);
    STATE.hw_ring.set_at((index.cast_unsigned() % HWROW_RING as u64) as usize, row);
}

/// GetOffset(camera, out, time, highway) of Highway::vfunc674 (stub 36), passed to X4 and noted with its answer.
pub fn offset(camera: Opaque, out: Address, time: f64, highway: Address) -> Opaque {
    stub_count(HWROW_CALL);
    let before = param(highway);
    let result = call_hw_offset(camera, out, time, highway);
    if !out.is_null() {
        note(0, highway, before, out.load_plain::<[u32; 4]>());
    }
    result
}

/// The spline parameter set to `t` through stub 36 + `k` (1 move, 2 frame), passed to X4 and noted with the spline
/// position after it.
pub fn set(k: u32, highway: Address, t: f32) {
    stub_count(HWROW_CALL + k);
    let before = param(highway);
    call_hw_set(Some(HWROW_CALL + k), highway, t);
    let mut v = [t.to_bits(), 0, 0, 0];
    if !highway.is_null() {
        let position = highway.offset(highway::SPLINE_POSITION).load_plain::<[u32; 3]>();
        v[1..].copy_from_slice(&position);
    }
    note(k, highway, before, v);
}

/// Highway row `index` as a status row: 0 when not written yet; "evicted" when overwritten.
pub fn row(index: u64, row: &mut Row) -> c_int {
    let count = STATE.hw_rows.load(Ordering::SeqCst);
    if index.cast_signed() >= count {
        return 0;
    }
    let ring = HWROW_RING as i64;
    if count > ring && index < (count - ring).cast_unsigned() {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let r = STATE.hw_ring.at((index % HWROW_RING as u64) as usize);
    let f = r.v.map(f32::from_bits);
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.text("site", SITES.get(r.site as usize).copied().unwrap_or("?"));
    row.hex64("key", r.key);
    row.uint("attention", r.attention);
    row.uint("mover", u32::from(r.mover));
    row.hex_digits("before", r.before, 8);
    row.key("v");
    for (i, bits) in r.v.iter().enumerate() {
        if i > 0 {
            row.append_text(",");
        }
        row.append_hex_digits(*bits, 8);
    }
    row.key("f");
    for (i, value) in f.iter().enumerate() {
        if i > 0 {
            row.append_text(",");
        }
        row.append_general(f64::from(*value), 9);
    }
    row.general("b", f64::from(f32::from_bits(r.before)), 9);
    row.end()
}

/// Arms the rows for ticks `from`..`from + ticks - 1` before the first admitted frame, with the group armed (frame
/// thread). Armed already: whether with these values.
pub fn rows_arm(ticks: c_uint, from: c_uint) -> bool {
    let last = u64::from(from).wrapping_add(u64::from(ticks)).wrapping_sub(1);
    if STATE.hw_from.get() != 0 {
        return gate::active() && STATE.hw_from.get() == u64::from(from) && STATE.hw_to.get() == last;
    }
    if armed_groups() & (1 << row_group::HIGHWAY_ROWS) == 0
        || !gate::active()
        || gate::boot_mode() == 0
        || gate::boot_phase() != 0
        || gate::tick() != 0
        || !gate::on_frame_thread()
        || ticks == 0
        || ticks > MAX_TICKS
        || from == 0
        || from > MAX_FROM
    {
        return false;
    }
    STATE.hw_rows.store(0, Ordering::SeqCst);
    STATE.hw_from.set(u64::from(from));
    STATE.hw_to.set(last);
    true
}
