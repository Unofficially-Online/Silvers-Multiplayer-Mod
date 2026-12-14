//! The ANIM_CLOCK row, a held sample's ANIM_CLOCK_HOLD_ROW and a kept definition's ANIM_CLOCK_DEF_ROW.
use core::ffi::c_int;
use core::sync::atomic::Ordering;

use x4::Row;
use x4::c::refer_slice;

use super::c_api;
use super::definition_keep::load;
use super::hold_rules::weapon_class;
use super::state::STATE;
use super::types::{DEF_TYPES, HOLD_RING, Reading};

/// Row `index` as an ANIM_CLOCK_HOLD_ROW; 0 when not there (C: animc_hold_row_text).
pub fn hold_row_text(index: u64, row: &mut Row) -> c_int {
    let count = STATE.hold_rows.load(Ordering::SeqCst);
    let ring = STATE.hold_ring.get();
    let limit = if count < HOLD_RING as i64 { count } else { HOLD_RING as i64 };
    if ring.is_null() || index >= limit as u64 {
        return 0;
    }
    // the kept C arm allocates HOLD_RING rows
    let r = &refer_slice(ring.cast_const(), HOLD_RING)[index as usize];
    let (tick, owner, end_bits) = (r.tick.get(), r.owner.get(), r.end_bits.get());
    let (kind, context, count, classes, frames) =
        (r.kind.get(), r.context.get(), r.count.get(), r.classes.get(), r.frames.get());
    let mut klass = c_api::world_key_none();
    let key = if owner != 0 { c_api::world_identity_key(owner, &mut klass) } else { 0 };
    row.u64("index", index);
    row.u64("tick", tick);
    row.char("kind", kind as u8);
    row.uint("context", context);
    row.hex64("key", key);
    row.uint("klass", klass);
    row.fixed("end", f64::from_bits(end_bits), 4);
    row.uint("listeners", count);
    row.key("classes");
    hex_list(row, &classes);
    row.key("frames");
    hex_list(row, &frames);
    row.end()
}

/// Values as hex, comma-separated.
fn hex_list(row: &mut Row, values: &[u32]) {
    for (i, value) in values.iter().enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_hex(*value);
    }
}

/// Kept definition `index` as an ANIM_CLOCK_DEF_ROW; 0 past the last. The first state's key is the asset's
/// (C: animc_definition_row_text).
pub fn definition_row_text(index: u32, row: &mut Row) -> c_int {
    let (count, d): (u32, Reading) = STATE.definitions_lock.with_shared(|| {
        let count = STATE.definition_count.get();
        let d = if index < count {
            load(&STATE.definitions[usize::from(STATE.definition_order.get()[index as usize])])
        } else {
            Reading::default()
        };
        (count, d)
    });
    if index >= count {
        return 0;
    }
    row.uint("index", index);
    row.uint("states", d.states);
    row.hex64("first", d.first_key);
    row.int("takes", i32::from(d.takes));
    row.key("types");
    row.append_uint(d.type_count);
    row.append_text(":");
    let shown = (d.type_count as usize).min(DEF_TYPES);
    if shown == 0 {
        row.append_text("-");
    } else {
        hex_list(row, &d.types[..shown]);
    }
    row.hex("owner", d.owner_vt);
    row.int("weapon", i32::from(weapon_class(d.owner_vt)));
    row.i64("holds", d.holds);
    row.i64("passed", d.passed);
    row.end()
}

/// The rule's name in the row.
fn rule_name(rule: i32) -> &'static str {
    match rule {
        3 => "events",
        2 => "next",
        0 => "ends",
        _ => "any",
    }
}

/// The ANIM_CLOCK row (C: animc_status).
pub fn status(row: &mut Row) {
    let (defs, weapons) = STATE.definitions_lock.with_shared(|| {
        let defs = STATE.definition_count.get();
        let order = STATE.definition_order.get();
        let weapons = order[..defs as usize]
            .iter()
            .map(|&i| u32::from(weapon_class(STATE.definitions[usize::from(i)].owner_vt.get())))
            .fold(0u32, u32::wrapping_add);
        (defs, weapons)
    });
    let counter = |value: &core::sync::atomic::AtomicI64| value.load(Ordering::SeqCst);
    row.int("installed", STATE.installed.get());
    row.i64("calls", counter(&STATE.calls));
    row.i64("earlier", counter(&STATE.earlier));
    row.i64("later", counter(&STATE.later));
    row.i64("same", counter(&STATE.same));
    row.i64("native", counter(&STATE.native));
    row.i64("held", counter(&STATE.held));
    row.i64("local", counter(&STATE.local));
    row.i64("events", counter(&STATE.local_events));
    row.i64("passed", counter(&STATE.events_passed));
    row.text("rule", rule_name(STATE.local_rule.get()));
    row.int("present", STATE.present_render.get());
    row.uint("defs", defs);
    row.uint("weapons", weapons);
    row.ctext("why", STATE.why.get());
    row.ctext("check", STATE.check_why.get());
    row.i64("catchups", counter(&STATE.catchups));
    row.i64("caught", counter(&STATE.caught));
    row.i64("picks", counter(&STATE.picks));
    row.i64("picks_local", counter(&STATE.picks_local));
    row.i64("forwarded", counter(&STATE.forwarded));
    row.i64("skipped", counter(&STATE.loops_skipped));
    row.key("rest");
    row.append_int(STATE.rest.get());
    row.append_text("/");
    row.append_i64(counter(&STATE.rests));
}
