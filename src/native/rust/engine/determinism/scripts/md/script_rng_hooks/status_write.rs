//! The SCRIPT_RNG status row: the arm, the entry counts by source and by unkeyed reason, the table, the ring, the
//! current and the last tick's tallies, the self time, the caches and the cue-path refusals. Every value is the
//! script RNG's or a neighbour's (imports), read when its key is written, as C does.
use x4::Row;

use super::c_api;
use super::types::{
    RING_ROWS, SOURCE_CUE, SOURCE_EVENT, SOURCE_EXEC, SOURCE_RAISE, SOURCE_RANGE, SOURCE_STACK, SOURCE_TIMED,
    SOURCE_WAIT, TALLY_LAST, TALLY_NOW, WHY_FOREIGN, WHY_MASKED, WHY_UNMAPPED, WHY_UNNAMED, WHY_UNREADABLE,
};

/// The script RNG's sources in the row's order: entries counted per hook place (C's SR_EXEC .. SR_RAISE).
const SOURCE_KEYS: [(&str, u32); 8] = [
    ("exec", SOURCE_EXEC),
    ("range", SOURCE_RANGE),
    ("event", SOURCE_EVENT),
    ("stack", SOURCE_STACK),
    ("cue", SOURCE_CUE),
    ("timed", SOURCE_TIMED),
    ("wait", SOURCE_WAIT),
    ("raise", SOURCE_RAISE),
];
/// The reasons an entry went unkeyed, in the row's order (C's SR_UNREADABLE .. SR_MASKED).
const WHY_KEYS: [(&str, u32); 5] = [
    ("unreadable", WHY_UNREADABLE),
    ("unmapped", WHY_UNMAPPED),
    ("unnamed", WHY_UNNAMED),
    ("foreign", WHY_FOREIGN),
    ("masked", WHY_MASKED),
];

/// The row (C's script_rng_status).
pub fn status_write(row: &mut Row<'_>) {
    let cursor = c_api::cursor();
    let dropped = if cursor > RING_ROWS { cursor - RING_ROWS } else { 0 };
    row.int("installed", c_api::script_rng_armed())
        .int("active", c_api::script_rng_active())
        .int("mode", c_api::script_rng_mode())
        .uint("mask", c_api::script_rng_mask())
        .int("restored", c_api::script_rng_restored())
        .int("exec_hook", c_api::npc_exec_installed())
        .int("exec_owned", c_api::script_rng_exec_owned())
        .int("cue_slot", c_api::cue_installed())
        .int("stack_slot", c_api::stack_installed());
    sources_write(row);
    row.i64("table_full", c_api::table_full())
        .i64("threads", c_api::threads())
        .uint("depth_max", c_api::depth_max())
        .uint("names", c_api::name_count())
        .i64("restores", c_api::restores())
        .i64("failures", c_api::failures())
        .i64("records", cursor)
        .i64("dropped", dropped)
        .uint("ring", RING_ROWS as u32)
        .u64("draws", c_api::draws())
        .i64("draws_unknown", c_api::draws_unknown());
    tallies_write(row);
    row.int("rows", c_api::script_rng_rows())
        .u64("self_us", c_api::microseconds(c_api::self_ticks()))
        .u64("cur_self_us", c_api::microseconds(c_api::tally_self(TALLY_NOW)))
        .u64("last_self_us", c_api::microseconds(c_api::tally_self(TALLY_LAST)))
        .i64("ai_hits", c_api::ai_hits())
        .i64("ai_misses", c_api::ai_misses())
        .int("identity_sealed", c_api::world_identity_sealed())
        .i64("created", c_api::created())
        .uint("options", c_api::script_rng_options())
        .i64("unmapped_keyed", c_api::unmapped_keyed())
        .i64("unkeyed_rows", c_api::unkeyed_rows())
        .i64("cue_refused", c_api::cue_path_refusals())
        .ctext("cue_refusal", c_api::cue_path_refusal());
    row.hex64("wakes", c_api::wake_digest()).append_text(":").append_u64(c_api::wake_steps());
    row.hex64("ai_wakes", c_api::ai_digest()).append_text(":").append_u64(c_api::ai_steps());
    row.u64("wake_last", c_api::wake_tick());
    for (_, source) in SOURCE_KEYS {
        row.append_text(if source == SOURCE_EXEC { ":" } else { "/" });
        row.append_uint(c_api::wake_source(source));
    }
    row.u64("ai_last", c_api::ai_tick())
        .append_text(":")
        .append_uint(c_api::ai_outer())
        .append_text(":")
        .append_hex64(c_api::ai_keyset());
}

/// The entry counts: the sum, each source, the scope kinds, then the unkeyed reasons (C's
/// script_rng_status_sources; the sum adds the eight sources in their order).
fn sources_write(row: &mut Row<'_>) {
    let entries =
        SOURCE_KEYS.iter().fold(0i64, |sum, &(_, source)| sum.wrapping_add(c_api::source_count(source)));
    row.i64("entries", entries);
    for (key, source) in SOURCE_KEYS {
        row.i64(key, c_api::source_count(source));
    }
    row.i64("outer", c_api::outer())
        .i64("child", c_api::child())
        .i64("same", c_api::same())
        .i64("nested_unkeyed", c_api::nested_unkeyed())
        .i64("unkeyed", c_api::unkeyed());
    for (key, why) in WHY_KEYS {
        row.i64(key, c_api::why_count(why));
    }
}

/// The current and the last tick's tallies (C's script_rng_status_tallies).
fn tallies_write(row: &mut Row<'_>) {
    tally_write(row, TALLY_NOW, CUR_KEYS);
    tally_write(row, TALLY_LAST, LAST_KEYS);
}

/// The keys of the current tick's tally, in the row's order.
const CUR_KEYS: [&str; 9] = [
    "cur_tick",
    "cur_entries",
    "cur_outer",
    "cur_child",
    "cur_unkeyed",
    "cur_draws",
    "cur_unknown",
    "cur_keyset",
    "cur_drawset",
];
/// The keys of the last tick's tally, in the row's order.
const LAST_KEYS: [&str; 9] = [
    "last_tick",
    "last_entries",
    "last_outer",
    "last_child",
    "last_unkeyed",
    "last_draws",
    "last_unknown",
    "last_keyset",
    "last_drawset",
];

/// One tally: tick, entries, outer, child, unkeyed, draws, unknown, keyset, drawset under `keys`.
fn tally_write(row: &mut Row<'_>, which: i32, keys: [&str; 9]) {
    row.u64(keys[0], c_api::tally_tick(which))
        .uint(keys[1], c_api::tally_entries(which))
        .uint(keys[2], c_api::tally_outer(which))
        .uint(keys[3], c_api::tally_child(which))
        .uint(keys[4], c_api::tally_unkeyed(which))
        .u64(keys[5], c_api::tally_draws(which))
        .uint(keys[6], c_api::tally_unknown(which))
        .hex64(keys[7], c_api::tally_keyset(which))
        .hex64(keys[8], c_api::tally_drawset(which));
}
