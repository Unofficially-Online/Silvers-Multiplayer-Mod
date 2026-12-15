//! Status, ranked samples and completed spikes in the order expected by the profile tools.
use core::cmp::Reverse;
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use x4::Row;

use super::c_api;
use super::state::{STATE, Table};
use super::types::*;

/// Snapshot the sampling counters for the UI.
pub fn status(row: &mut Row<'_>) {
    let totals = &STATE.totals;
    row.int("armed", STATE.armed.get())
        .uint("period_ms", STATE.period_ms.get())
        .uint("modules", STATE.module_count.get())
        .u64("samples", totals.samples.load(Relaxed))
        .u64("step", totals.step.load(Relaxed))
        .u64("walked", totals.walked.load(Relaxed))
        .key("leaf")
        .append_u64(totals.leaf_x4.load(Relaxed))
        .append_text("/")
        .append_u64(totals.leaf_gate.load(Relaxed))
        .append_text("/")
        .append_u64(totals.leaf_other.load(Relaxed))
        .append_text("/")
        .append_u64(totals.leaf_unknown.load(Relaxed))
        .u64("truncated", totals.truncated.load(Relaxed))
        .u64("unwalked", totals.unwalked.load(Relaxed))
        .u64("faults", totals.faults.load(Relaxed))
        .u64("failed", totals.failed.load(Relaxed))
        .u64("dropped", totals.dropped.load(Relaxed))
        .u64("frames", totals.frames.load(Relaxed))
        .u64("pause_us", totals.pause_us.load(Relaxed))
        .u64("pause_max_us", totals.pause_max_us.load(Relaxed))
        .u64("retargets", totals.retargets.load(Relaxed))
        .ctext("stage", STATE.stage.get());
}

/// Retain the most frequent entries with ascending keys breaking ties.
fn snapshot(table: &Table) {
    let rank = |entry: &Count| (Reverse(entry.count), entry.key);
    let mut n = 0;
    table.top.with_mut(|top| {
        for bucket in &table.counts {
            let item = bucket.snapshot();
            if item.count == 0 {
                continue;
            }
            if n < TOP {
                top[n] = item;
                n += 1;
            } else if let Some(low) = top.iter_mut().max_by_key(|c| rank(c))
                && rank(&item) < rank(low)
            {
                *low = item;
            }
        }
        top[..n].sort_unstable_by_key(rank);
    });
    table.len.set(n as u32);
}

/// Emit the mark at this index or a member of the three lists captured on the first inner row.
pub fn profile(index: u32, row: &mut Row<'_>) -> i32 {
    if (index as usize) < MARKS {
        let mark = &STATE.marks[index as usize];
        row.uint("index", index)
            .text("kind", "mark")
            .ctext("label", mark.label.get())
            .hex("rva", mark.rva.get())
            .u64("count", mark.count.get())
            .u64("step", mark.step.get());
        return row.end();
    }
    let mut k = index - MARKS as u32;
    if k == 0 {
        snapshot(&STATE.inner);
        snapshot(&STATE.gate);
        snapshot(&STATE.callers);
    }
    for (table, kind, flag) in [
        (&STATE.inner, "inner", "site"),
        (&STATE.gate, "gate", "calls"),
        (&STATE.callers, "gatecaller", "leaf"),
    ] {
        let len = table.len.get();
        if k >= len {
            k -= len;
            continue;
        }
        let item = table.top.at(k as usize);
        row.uint("index", index).text("kind", kind);
        if flag == "leaf" {
            row.hex("rva", item.key & ((1 << 24) - 1))
                .hex("leaf", STATE.leaves.at((item.key >> 24) as usize));
        } else {
            // The reference writer uses signed fields here, including in widest mode.
            row.hex("rva", item.key & !SITE).int(flag, i32::from(item.key & SITE != 0));
        }
        row.u64("count", item.count).u64("step", item.step);
        return row.end();
    }
    0
}

/// Retrieve and cache the first fifteen bytes of a module's base name before the first dot.
fn module_name(index: u32) -> [u8; 16] {
    let i = index as usize;
    let mut name = [0; 16];
    if index >= STATE.module_count.get() || i >= MODULES {
        name[0] = b'm';
        return name;
    }
    if STATE.names.at2(i, 0) != 0 {
        return STATE.names.at(i);
    }
    let mut path = [0u8; 260];
    let n = c_api::file_name(STATE.modules.at(i).base, &mut path);
    if n < path.len() {
        let file = path[..n].rsplit(|&b| b == b'/' || b == b'\\').next().unwrap_or_default();
        for (dest, &byte) in name[..15].iter_mut().zip(file) {
            if byte == 0 || byte == b'.' {
                break;
            }
            *dest = byte;
        }
    }
    if name[0] == 0 {
        name[0] = b'm';
    }
    STATE.names.set_at(i, name);
    name
}

/// Format a game, gate, unrecognised or external frame in the stack list.
fn frame(row: &mut Row<'_>, code: u64) {
    let module = (code >> 32) as u32;
    match module {
        NO_MODULE => {
            row.append_text("?,");
            return;
        }
        GAME => {}
        own if own == STATE.own.get() => {
            row.append_text("g:");
        }
        _ => {
            let name = module_name(module);
            let n = name.iter().position(|&b| b == 0).unwrap_or(name.len());
            row.append_chars(&name[..n]).append_text(":");
        }
    }
    row.append_hex(code as u32).append_text(",");
}

/// Write one completed window, preserving partial output when a fixed-size buffer fills.
fn write_spike(row: &mut Row<'_>, spike: &Spike) {
    row.u64("tick", spike.tick)
        .u64("dur_us", spike.us)
        .uint("samples", spike.samples)
        .uint("lost", spike.lost)
        .key("marks");
    for (i, &count) in spike.marks.iter().enumerate() {
        if !row.fits() {
            break;
        }
        if count != 0 {
            row.append_ctext(STATE.marks[i].label.get()).append_text(":").append_uint(count).append_text(",");
        }
    }
    row.key("top");
    for peak in &spike.peaks {
        if !row.fits() {
            break;
        }
        if peak.count != 0 {
            row.append_hex(peak.key & !SITE)
                .append_text(if peak.key & SITE != 0 { "s" } else { "" })
                .append_text(":")
                .append_uint(peak.count)
                .append_text(",");
        }
    }
    for (rank, peak) in spike.peaks.iter().enumerate() {
        if !row.fits() {
            break;
        }
        if peak.count != 0 && peak.depth != 0 {
            row.key_indexed("stack", rank as u32);
            let cap = if rank == 0 { FRAMES } else { MORE };
            for &code in &peak.stack[..cap.min(peak.depth as usize)] {
                if !row.fits() {
                    break;
                }
                frame(row, code);
            }
        }
    }
}

/// Leave the output untouched if the ring is empty. Consume even a row that did not fit.
pub fn spike<'a>(begin: impl FnOnce() -> Row<'a>) -> i32 {
    let tail = STATE.spike_tail.load(Relaxed);
    let head = STATE.spike_head.compare_exchange(0, 0, SeqCst, SeqCst).unwrap_or_else(|v| v);
    if tail >= head {
        return 0;
    }
    let spike = STATE.spikes.at(tail as usize % RING);
    let mut row = begin();
    write_spike(&mut row, &spike);
    STATE.spike_tail.swap(tail.wrapping_add(1), SeqCst);
    row.end()
}
