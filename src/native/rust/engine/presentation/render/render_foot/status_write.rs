//! The frame and stop summaries read the C counters without taking a lock.
use x4::Row;

use super::types::SLOTS;
use super::{c_api, control_arm};

/// Count named and sampled slots before starting the status buffer.
pub fn counts() -> (u32, u32) {
    let mut named = 0;
    let mut live = 0;
    for slot in 1..=SLOTS {
        named += u32::from(c_api::named(slot) != 0);
        live += u32::from(c_api::item(slot).valid.get());
    }
    (named, live)
}

/// Append the sample and draw totals through the walking camera diagnostics.
fn samples(row: &mut Row) {
    row.u64("samples", c_api::samples());
    row.u64("sampled", c_api::sampled());
    row.u64("dead", c_api::dead());
    row.u64("not_npc", c_api::not_npc());
    row.u64("no_block", c_api::no_block());
    row.u64("first", c_api::first());
    row.u64("moved", c_api::moved());
    row.u64("still", c_api::still());
    row.u64("snaps", c_api::snaps());
    row.u64("reparented", c_api::reparented());
    row.u64("frames", c_api::frames());
    row.u64("swapped", c_api::swapped());
    row.u64("restores", c_api::restores());
    row.u64("stale", c_api::stale());
    row.general("disp_m", c_api::disp_max(), 4);
    row.u64("foreign", c_api::foreign());
    row.u64("nested", c_api::nested());
    row.i64("failures", c_api::failures());
    row.int("restored", c_api::restored());
    row.key("rows");
    row.append_u64(c_api::rows_n());
    row.append_text("/");
    row.append_i64(c_api::row_seq());
    row.key("anim");
    row.append_u64(c_api::anim_reads());
    row.append_text("/");
    row.append_u64(c_api::anim_fail());
    row.key("walk");
    row.append_int(c_api::walk_on());
    row.append_text("/");
    row.append_u64(c_api::walk_frames());
    row.append_text("/");
    row.append_u64(c_api::walk_steps());
}

/// Keep the configured mode and maximum jump in millimetres in the original field order.
pub fn status(row: &mut Row, named: u32, live: u32) {
    row.ctext("mode", control_arm::name(c_api::mode()));
    row.int("armed", c_api::armed());
    row.int("active", c_api::active());
    row.ctext("stage", c_api::stage());
    row.ctext("why", c_api::why());
    row.uint("named", named);
    row.uint("live", live);
    samples(row);
    row.key("follow");
    row.append_u64(c_api::places());
    row.append_text("/");
    row.append_u64(c_api::place_other_room());
    row.append_text("/");
    row.append_u64(c_api::place_snaps());
    row.append_text("/");
    row.append_u64(c_api::followed());
    row.key("jump");
    row.append_u64(c_api::floors());
    row.append_text("/");
    row.append_u64(c_api::airborne());
    row.append_text("/");
    row.append_u64(c_api::no_floor());
    row.append_text("/");
    row.append_u64(c_api::lift_wild());
    row.append_text("/");
    row.append_u64(c_api::lifted());
    row.append_text("/");
    row.append_fixed(c_api::lift_max() * 1000.0, 0);
    row.append_text("/");
    row.append_u64(c_api::landings());
    row.u64("across", c_api::place_across());
    row.u64("carry", c_api::carried());
    row.append_text("/");
    row.append_fixed(c_api::carry_max() * 1000.0, 0);
    row.u64("parts", c_api::part_fixed());
    row.append_text("/").append_fixed(c_api::part_max() * 1000.0, 0);
    row.append_text("/").append_u64(c_api::part_tries());
    row.append_text("/").append_u64(c_api::part_far());
    row.text("pivot", if c_api::pivot_on() != 0 { "on" } else { "off" });
    row.append_text("/").append_u64(c_api::pivot_frames());
    row.append_text("/").append_u64(c_api::pivot_held());
    row.append_text("/").append_fixed(c_api::pivot_max() * 1000.0, 0);
}
