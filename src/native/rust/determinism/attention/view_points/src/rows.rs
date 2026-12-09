//! Diagnostic rows, DEFAULT OFF (native_gate_view_rows): one row whenever an object's evaluated level (and in
//! 'observe' its camera level) changes, with what asked for the evaluation; and the table of evaluation callers.
use core::ffi::{c_int, c_void};
use core::sync::atomic::Ordering;

use x4::data::component;
use x4::{Row, bridge, image, mem, os, stack};

use crate::neighbours::*;
use crate::state::*;

const NO_FRAME: u32 = 0xffff_ffff;
/// Frames the trigger search looks at (24 above SetAttention and the chain).
const TRIGGER_STACK: usize = 24 + VIEW_ROW_CHAIN;
/// The change table's hash: Fibonacci hashing of the object's address down to 18 bits.
const SEEN_MULTIPLIER: u64 = 0x9e37_79b9_7f4a_7c15;
const SEEN_SHIFT: u32 = 46;

/// The first image return address above SetAttention and, with `chain`, the next `depth` image return addresses
/// above it (who asked the caller); NO_FRAME when absent.
pub fn trigger_depth(chain: Option<&mut [u32]>, depth: usize) -> u32 {
    let mut frames = [core::ptr::null_mut::<c_void>(); TRIGGER_STACK];
    let n = stack::capture(1, &mut frames);
    let mut trigger = NO_FRAME;
    let mut k = 0usize;
    let mut chain = chain;
    if let Some(c) = chain.as_deref_mut() {
        c[..depth].fill(NO_FRAME);
    }
    for &frame in &frames[..n] {
        let p = frame.cast::<u8>().cast_const();
        if !image::contains(p) {
            continue;
        }
        let rva = image::r(p);
        if component::range::SET_ATTENTION.holds(rva) {
            continue;
        }
        if trigger == NO_FRAME {
            trigger = rva;
            if chain.is_none() {
                break;
            }
            continue;
        }
        match chain.as_deref_mut() {
            Some(c) if k < depth => {
                c[k] = rva;
                k += 1;
            }
            _ => break,
        }
    }
    trigger
}

pub fn trigger_chain(chain: Option<&mut [u32]>) -> u32 {
    trigger_depth(chain, 4)
}

pub fn trigger() -> u32 {
    trigger_chain(None)
}

pub fn row_note(object: *mut c_void, level: c_int, camera: c_int) {
    if bridge::loading() {
        return; // loading evaluations are not compared
    }
    if view_rows_started.get() == 0 {
        view_row_seen.fill(RowSeen::ZERO);
        view_rows_started.set(1);
    }
    let mut h =
        ((((object as u64).wrapping_mul(SEEN_MULTIPLIER)) >> SEEN_SHIFT) as usize) & (VIEW_ROW_SEEN - 1);
    let mut n = 0;
    while n < VIEW_ROW_SEEN {
        let seen = view_row_seen.at(h).object;
        if seen.is_null() || seen == object.cast_const() {
            break;
        }
        n += 1;
        h = (h + 1) & (VIEW_ROW_SEEN - 1);
    }
    if n == VIEW_ROW_SEEN {
        view_row_full.bump();
        return;
    }
    let seen = view_row_seen.at(h);
    if seen.object == object.cast_const() && seen.level == level && seen.camera == camera {
        return;
    }
    view_row_seen.set_at(h, RowSeen { object: object.cast_const(), level, camera });
    let mut r = ViewRow::ZERO;
    r.tick = bridge::tick();
    r.level = level;
    r.camera = camera;
    r.vtable = NO_FRAME;
    r.trigger = trigger_depth(Some(&mut r.chain), VIEW_ROW_CHAIN);
    let mut klass = x4vp_c_key_none();
    if let Some(vt) = mem::read::<*mut u8>(object.cast()) {
        if image::contains(vt) {
            r.vtable = image::r(vt);
        }
    }
    if let Some(runtime) = mem::read_at::<u64>(object.cast(), component::RUNTIME_ID.offset) {
        if runtime != 0 {
            r.key = x4vp_c_identity_key(runtime, &mut klass);
        }
    }
    r.klass = klass as u8;
    let index = view_rows.fetch_add(1, Ordering::SeqCst);
    view_row_ring.set_at((index as u64 % VIEW_ROW_RING as u64) as usize, r);
}

/// Row `index` as text; 0 when there is none (or it does not fit).
pub fn row(index: u64, out: &mut Row<'_>) -> bool {
    let count = view_rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return false;
    }
    if count > VIEW_ROW_RING as i64 && index < (count - VIEW_ROW_RING as i64) as u64 {
        out.append_text("index=").append_u64(index).append_text(" evicted=1");
        return true;
    }
    let r = view_row_ring.at((index % VIEW_ROW_RING as u64) as usize);
    out.append_text("index=")
        .append_u64(index)
        .append_text(" tick=")
        .append_u64(r.tick)
        .append_text(" key=")
        .append_hex64(r.key)
        .append_text(" klass=")
        .append_uint(u32::from(r.klass))
        .append_text(" vtable=")
        .append_hex_digits(r.vtable, 8)
        .append_text(" level=")
        .append_int(r.level)
        .append_text(" camera=")
        .append_int(r.camera)
        .append_text(" trigger=")
        .append_hex_digits(r.trigger, 8)
        .append_text(" chain=")
        .append_hex_digits(r.chain[0], 8)
        .append_text(",")
        .append_hex_digits(r.chain[1], 8)
        .append_text(",")
        .append_hex_digits(r.chain[2], 8)
        .append_text(",")
        .append_hex_digits(r.chain[3], 8);
    true
}

pub fn caller_add(trigger: u32, caller: u32) {
    let count = view_caller_count.get() as usize;
    let mut i = 0usize;
    while i < count {
        let c = view_callers.at(i);
        if !(c.trigger < trigger || (c.trigger == trigger && c.caller < caller)) {
            break;
        }
        i += 1;
    }
    if i < count {
        let c = view_callers.at(i);
        if c.trigger == trigger && c.caller == caller {
            view_callers.set_at(i, Caller { count: c.count.wrapping_add(1), ..c });
            return;
        }
    }
    if count == VIEW_CALLERS {
        view_caller_other.bump();
        return;
    }
    let mut j = count;
    while j > i {
        view_callers.set_at(j, view_callers.at(j - 1));
        j -= 1;
    }
    view_callers.set_at(i, Caller { trigger, caller, count: 1 });
    view_caller_count.bump();
}

pub fn caller_note() {
    if bridge::loading() {
        return; // loading evaluations are not compared
    }
    let mut chain = [0u32; 4];
    let trigger = trigger_chain(Some(&mut chain));
    caller_add(trigger, chain[0]);
}

/// The callers table as text (at least "-") into a buffer of `out.len()` bytes; stops before a pair that would
/// not fit.
pub fn callers_text(out: &mut [u8]) {
    let cap = out.len();
    let mut k = 0usize;
    out[0] = b'-';
    out[1] = 0;
    for i in 0..view_caller_count.get() as usize {
        let c = view_callers.at(i);
        let mut item = [0u8; 48];
        let mut row = Row::begin(&mut item);
        if k != 0 {
            row.append_text(",");
        }
        row.append_hex(c.trigger).append_text("/").append_hex(c.caller).append_text(":").append_u64(c.count);
        let n = row.finish();
        if n == 0 || k + n + 1 > cap {
            break;
        }
        let n_copy = n.min(item.len() - 1);
        out[k..k + n_copy].copy_from_slice(&item[..n_copy]);
        out[k + n_copy] = 0;
        k += n;
    }
}

pub fn rows_arm() -> bool {
    if view_installed.get() == 0 || os::thread_id() != bridge::ui_thread() {
        return false;
    }
    if view_rows_armed.get() == 0 {
        view_row_seen.fill(RowSeen::ZERO);
        view_rows.store(0, Ordering::SeqCst);
        view_row_full.set(0);
        view_rows_started.set(0);
        view_caller_count.set(0);
        view_caller_other.set(0);
        view_rows_armed.set(1);
    }
    true
}
