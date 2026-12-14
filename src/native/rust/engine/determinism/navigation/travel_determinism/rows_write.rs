//! The PATH_JOIN row (the last pathing join's parts) and the TRAVEL_DETERMINISM status row.
use core::sync::atomic::Ordering;

use x4::Row;

use super::c_api::id_cache_counts;
use super::state::STATE;
use super::types::{POST_NAMES, POST_PARTS, PRE_NAMES, PRE_PARTS};

/// The last join's parts when it took at least `min_us` (C's travel_join_row): 0 below it.
pub fn write_join_row(row: &mut Row<'_>, min_us: u64) -> i32 {
    let total =
        STATE.rel_pre_us.get().wrapping_add(STATE.rel_wait_us.get()).wrapping_add(STATE.rel_post_us.get());
    if total < min_us {
        return 0;
    }
    row.u64("pre", STATE.rel_pre_us.get());
    row.u64("wait", STATE.rel_wait_us.get());
    row.u64("post", STATE.rel_post_us.get());
    row.u64("head", STATE.head_us.get());
    row.u64("span", STATE.span_us.get());
    row.u64("tail", STATE.tail_us.get());
    for (i, name) in PRE_NAMES.iter().enumerate().take(PRE_PARTS) {
        if !row.fits() {
            break;
        }
        row.word("pre_").append_text(name).append_text("=").append_u64(STATE.last_pre_part_us.at(i));
    }
    for (i, name) in POST_NAMES.iter().enumerate().take(POST_PARTS) {
        if !row.fits() {
            break;
        }
        row.word("post_").append_text(name).append_text("=").append_u64(STATE.last_post_part_us.at(i));
    }
    row.end()
}

/// The TRAVEL_DETERMINISM status row: the pass, the batches, the order hash, the identity cache and the timings.
pub fn write_status(row: &mut Row<'_>) -> i32 {
    row.int("armed", STATE.active.load(Ordering::SeqCst));
    row.int("installed", STATE.installed.raw());
    row.u64("tick", STATE.tick.get());
    row.u64("passes", STATE.passes.get());
    row.uint("batches", STATE.ordinal.get());
    row.u64("agents", STATE.pass_agents.get());
    row.hex64("order", STATE.pass_hash.get());
    row.u64("pass_us", STATE.last_us.get());
    row.u64("max_us", STATE.max_us.get());
    row.u64("total_batches", STATE.batches.get());
    row.u64("unmapped", STATE.unmapped.get());
    row.i64("forwarded", STATE.forwarded.load(Ordering::SeqCst));
    row.int("restored", STATE.restored.raw());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::SeqCst));
    let (hits, misses, slabs) = id_cache_counts();
    row.u64("id_hits", hits);
    row.u64("id_misses", misses);
    row.uint("id_slabs", slabs);
    row.u64("join_pre_us", STATE.rel_pre_us.get());
    row.u64("join_wait_us", STATE.rel_wait_us.get());
    row.u64("join_post_us", STATE.rel_post_us.get());
    row.u64("head_us", STATE.head_us.get());
    row.u64("span_us", STATE.span_us.get());
    row.u64("tail_us", STATE.tail_us.get());
    row.u64("sum_join_pre_us", STATE.sum_pre_us.get());
    row.u64("sum_join_wait_us", STATE.sum_wait_us.get());
    row.u64("sum_join_post_us", STATE.sum_post_us.get());
    row.u64("sum_head_us", STATE.sum_head_us.get());
    row.u64("sum_span_us", STATE.sum_span_us.get());
    row.u64("sum_tail_us", STATE.sum_tail_us.get());
    row.u64("sum_pass_us", STATE.sum_pass_us.get());
    for (i, name) in PRE_NAMES.iter().enumerate().take(PRE_PARTS) {
        if !row.fits() {
            break;
        }
        row.word("sum_pre_").append_text(name).append_text("_us=").append_u64(STATE.sum_pre_part_us.at(i));
    }
    for (i, name) in POST_NAMES.iter().enumerate().take(POST_PARTS) {
        if !row.fits() {
            break;
        }
        row.word("sum_post_").append_text(name).append_text("_us=").append_u64(STATE.sum_post_part_us.at(i));
    }
    row.end()
}
