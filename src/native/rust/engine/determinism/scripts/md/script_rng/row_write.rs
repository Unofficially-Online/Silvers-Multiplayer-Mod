//! One census row as text (C's md/script_rng/rows.h): the probe walks absolute indices until nil; evicted rows
//! report evicted=1 so it keeps going.
use core::sync::atomic::Ordering;

use x4::Row;

use super::state::STATE;
use super::types::{OPTION_TRACE, RING_ROWS};

/// Census rows written so far (C's Interlocked read of the cursor).
pub fn read_cursor() -> i64 {
    STATE.cursor.load(Ordering::SeqCst)
}

/// Row `index` (below `cursor`) into `row`.
pub fn write_row(index: u64, cursor: i64, row: &mut Row<'_>) {
    if cursor > RING_ROWS as i64 && index < (cursor - RING_ROWS as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return;
    }
    let r = &STATE.ring[(index % RING_ROWS as u64) as usize];
    let mut name = r.name.get().map(|c| c as u8);
    let last = name.len() - 1;
    name[last] = 0;
    let length = name.iter().position(|&c| c == 0).unwrap_or(name.len());
    for c in &mut name[..length] {
        if *c <= 32 || *c > 126 || *c == b'|' {
            *c = b'_';
        }
    }
    row.u64("index", index);
    row.u64("tick", r.tick.get());
    row.uint("src", u32::from(r.source.get()));
    row.uint("state", u32::from(r.state.get()));
    row.uint("kind", u32::from(r.kind.get()));
    row.uint("inst", u32::from(r.instance.get()));
    row.uint("depth", r.depth.get());
    row.hex64("owner", r.owner.get());
    row.hex64("stream", r.stream.get());
    row.hex64("detail", r.detail.get());
    row.u64("ord", r.ordinal.get());
    row.hex64("key", r.key.get());
    row.hex64("parent", r.parent.get());
    row.uint("seeded", u32::from(r.seeded.get()));
    row.hex64("seed", r.seed.get());
    row.hex64("exit", r.exit.get());
    row.i64("draws", if r.draws.get() == u32::MAX { -1 } else { i64::from(r.draws.get()) });
    if length == 0 {
        row.text("name", "-");
    } else {
        row.chars("name", &name[..length]);
    }
    row.hex64("caller", r.caller.get());
    row.uint("why", u32::from(r.why.get()));
    if STATE.options.get() & OPTION_TRACE != 0 {
        row.key("pc");
        row.append_hex_u64(r.pc_begin.get());
        row.append_text("..");
        row.append_hex_u64(r.pc_end.get());
        row.key("range");
        row.append_hex_u64(r.range_begin.get());
        row.append_text("..");
        row.append_hex_u64(r.range_end.get());
    }
}
