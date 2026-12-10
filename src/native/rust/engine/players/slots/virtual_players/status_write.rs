//! The status row and the measurement rows (C's snprintf texts, byte for byte): regions, per-region hashes, a
//! class's raw bytes, the neighbours, the undeclared guard bytes and the InputMapping census.
use core::ffi::c_int;

use x4::Row;

use super::c_api;
use super::regions_read::region_hash;
use super::state::STATE;
use super::types::{FNV_OFFSET, GUARD_COUNT, PAGE, class, handler};

/// The multimaps' names in the census row.
const MAP_NAMES: [&str; 3] = ["action", "state", "range"];
/// Undeclared ranges listed at most.
const RANGES_MAX: u32 = 64;

/// A comma before every item but the first ("%s" of `n ? "," : ""`).
fn comma(row: &mut Row<'_>) {
    if !row.is_empty() {
        row.append_text(",");
    }
}

/// The status row (vpl_status): 0 when not armed or it does not fit; the 'construct' spike's part follows.
pub fn status(row: &mut Row<'_>) -> c_int {
    if STATE.armed.get() == 0 {
        return 0;
    }
    let hash = STATE.class_hash.load();
    let changes = STATE.class_changes.load();
    let spike = c_api::spike_mode() != 0;
    row.text("mode", if spike { "construct" } else { "observe" })
        .ctext("stage", STATE.stage.get())
        .u64("passes", STATE.passes.get())
        .u64("tick", STATE.last_tick.get())
        .int("player", i32::from(!STATE.seen_player.get().is_null()))
        .int("controller", i32::from(!STATE.seen_controller.get().is_null()))
        .u64("missing", STATE.missing.get())
        .u64("unbound", STATE.unbound.get())
        .u64("reentry", STATE.reentry_seen.get())
        .u64("identity", STATE.identity_changes.get())
        .hex64("sim", hash[class::SIM as usize])
        .hex64("device", hash[class::DEVICE as usize])
        .hex64("local", hash[class::LOCAL as usize])
        .hex64("option", hash[class::OPTION as usize])
        .hex64("shared", hash[class::SHARED as usize])
        .hex64("config", hash[class::CONFIG as usize])
        .hex_u64("changed", STATE.changed_mask.get())
        .key("changes");
    for (i, cls) in
        [class::SIM, class::DEVICE, class::LOCAL, class::OPTION, class::SHARED].into_iter().enumerate()
    {
        if i > 0 {
            row.append_text("/");
        }
        row.append_u64(changes[cls as usize]);
    }
    row.u64("config_changes", STATE.config_changes.get())
        .u64("undeclared", STATE.undeclared_changes.get())
        .int("census", STATE.census_done.get())
        .uint("nodes", STATE.census_nodes.get())
        .u64("read_failures", STATE.read_failures.get());
    if row.is_empty() || !row.fits() {
        return 0;
    }
    if spike {
        let mut more = 0;
        row.write_part(|rest| {
            more = c_api::spike_status(rest);
            more
        });
        if more == 0 {
            return 0;
        }
    }
    row.len() as c_int
}

/// name:class:changes:first:last per region (vpl_regions_text): 0 when it does not fit.
pub fn regions_text(row: &mut Row<'_>) -> c_int {
    for (i, region) in c_api::regions().iter().enumerate() {
        comma(row);
        row.append_ctext(region.name)
            .append_text(":")
            .append_ctext(c_api::class_name(usize::from(region.cls)))
            .append_text(":")
            .append_u64(STATE.region_changes.at(i))
            .append_text(":")
            .append_u64(STATE.region_first.at(i))
            .append_text(":")
            .append_u64(STATE.region_last.at(i));
        if !row.fits() {
            return 0;
        }
    }
    row.len() as c_int
}

/// name:fnv64 per region of the last pass, in table order (vpl_hashes_text): 0 before a pass or when it does not
/// fit (lanes compare these to find a differing region).
pub fn hashes_text(row: &mut Row<'_>) -> c_int {
    if STATE.have_prev.get() == 0 {
        return 0;
    }
    let mut at = 0usize;
    for region in c_api::regions() {
        let h = STATE.prev.with_mut(|prev| region_hash(region, &prev[at..], FNV_OFFSET));
        at += region.size as usize;
        comma(row);
        row.append_ctext(region.name).append_text(":").append_hex64(h);
        if !row.fits() {
            return 0;
        }
    }
    row.len() as c_int
}

/// The last pass's raw bytes of class `cls` as hex, table order (vpl_raw_text): 0 before a pass, for a class out of
/// range, or when it does not fit (config/option values to diff lanes). `out` starts empty.
pub fn raw_text(cls: u32, out: &mut [u8]) -> c_int {
    if STATE.have_prev.get() == 0 || cls < class::SIM || cls as usize >= class::CLASSES {
        return 0;
    }
    let mut n = 0usize;
    let mut at = 0usize;
    for region in c_api::regions() {
        let size = region.size as usize;
        if u32::from(region.cls) == cls {
            if n + 2 * size + 1 >= out.len() {
                return 0;
            }
            STATE.prev.with_mut(|prev| c_api::hex(&prev[at..at + size], &mut out[n..]));
            n += 2 * size;
        }
        at += size;
    }
    n as c_int
}

/// name:passes for every neighbour, passes in which any of its guard bytes changed (vpl_neighbours_text): 0 when
/// it does not fit.
pub fn neighbours_text(row: &mut Row<'_>) -> c_int {
    for (k, neighbour) in c_api::neighbours().iter().enumerate() {
        comma(row);
        row.append_ctext(neighbour.name).append_text(":").append_u64(STATE.neighbour_changes.at(k));
        if !row.fits() {
            return 0;
        }
    }
    row.len() as c_int
}

/// Undeclared guard-page bytes that ever changed, as RVA ranges rva+length (vpl_undeclared_text): at most 64; the
/// ranges that fit when the next one does not.
pub fn undeclared_text(row: &mut Row<'_>) -> c_int {
    let mut ranges = 0u32;
    let ever = |g: usize, i: usize| (STATE.guard_ever.at2(g, i >> 3) >> (i & 7)) & 1 != 0;
    for g in 0..GUARD_COUNT {
        let page = c_api::guard_page(g);
        let mut i = 0usize;
        while i < PAGE {
            if !ever(g, i) {
                i += 1;
                continue;
            }
            let mut j = i;
            while j < PAGE && ever(g, j) {
                j += 1;
            }
            let n = row.len() as c_int;
            if ranges >= RANGES_MAX {
                return n;
            }
            ranges += 1;
            comma(row);
            row.append_hex(page.wrapping_add(i as u32)).append_text("+").append_uint((j - i) as u32);
            if !row.fits() {
                return n;
            }
            i = j;
        }
    }
    row.len() as c_int
}

/// kind:class=count per multimap, then the unknown/addon registrations kind:class:id:rva and the dropped count
/// (vpl_census_text): 0 when it does not fit.
pub fn census_text(row: &mut Row<'_>) -> c_int {
    row.append_text("census=").append_int(STATE.census_done.get()).append_text(" nodes=");
    row.append_uint(STATE.census_nodes.get());
    if !row.fits() {
        return 0;
    }
    for (k, name) in MAP_NAMES.iter().enumerate() {
        for c in 0..handler::KINDS {
            let count = STATE.census.at2(k, c);
            if count != 0 {
                row.append_text(" ").append_text(name).append_text(".");
                row.append_ctext(c_api::handler_name(c)).append_text("=").append_uint(count);
                if !row.fits() {
                    return 0;
                }
            }
        }
    }
    for i in 0..STATE.census_listed.get() as usize {
        let entry = STATE.census_list.at(i);
        row.append_text(if i > 0 { "," } else { " list=" })
            .append_text(MAP_NAMES[usize::from(entry.kind)])
            .append_text(":")
            .append_ctext(c_api::handler_name(usize::from(entry.cls)))
            .append_text(":0x")
            .append_hex(u32::from(entry.id))
            .append_text(":")
            .append_hex(entry.rva);
        if !row.fits() {
            return 0;
        }
    }
    let dropped = STATE.census_dropped.get();
    if dropped != 0 {
        row.append_text(" dropped=").append_uint(dropped);
        if !row.fits() {
            return 0;
        }
    }
    row.len() as c_int
}
