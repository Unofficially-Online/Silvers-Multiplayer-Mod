//! The census of one measured call: the status counters, the call's ordinal in its (tick, script scope) and its
//! row in the ring. UI thread only (after the call's write, if any).
use x4::gate;

use super::c_api;
use super::state::{STATE, add_plain, count};
use super::types::{FindRow, IDS, Measure, NAME_BYTES, SCOPE_PROBES, SCOPES, ScopeEntry, mode, site};

/// The call's ordinal in its (tick, scope), 1 for the first; 0 when the bounded table is exhausted (C's
/// find_order_ordinal). The table is cleared when the tick changes.
fn compute_ordinal(tick: u64, scope: u64) -> u64 {
    if STATE.scopes_tick.get() != tick {
        STATE.scopes.with_mut(|scopes| scopes.iter_mut().for_each(|s| *s = ScopeEntry::ZERO));
        STATE.scopes_tick.set(tick);
    }
    let mask = SCOPES as u64 - 1;
    let first = (c_api::lockstep_mix(scope ^ c_api::lockstep_mix(tick)) & mask) as u32;
    for n in 0..SCOPE_PROBES {
        let i = (u64::from(first.wrapping_add(n)) & mask) as usize;
        let mut s = STATE.scopes.at(i);
        if s.used == 0 {
            s.used = 1;
            s.tick = tick;
            s.scope = scope;
            s.count = 1;
            STATE.scopes.set_at(i, s);
            return 1;
        }
        if s.scope == scope {
            s.count = s.count.wrapping_add(1);
            STATE.scopes.set_at(i, s);
            return u64::from(s.count);
        }
    }
    0
}

/// One row into the ring at the next cursor (C's find_order_record): the first keys in the order written and the
/// script's name cut to 63 bytes.
fn log_row(mut row: FindRow, name: Option<&[u8]>) {
    let index = count(&STATE.counters.cursor) - 1;
    row.shown = if row.count < IDS as u32 { row.count } else { IDS as u32 };
    for i in 0..row.shown as usize {
        row.ids[i] = STATE.work.entries.at(i).saved;
    }
    if let Some(name) = name {
        let n = name.len().min(NAME_BYTES - 1);
        row.name[..n].copy_from_slice(&name[..n]);
    }
    STATE.ring.set_at(((index as u64) % super::types::RING as u64) as usize, row);
}

/// The counters and the row of one measured call of `raw` candidates at `call_site` (C's find_order_finish).
pub fn log_call(raw: u32, m: &Measure, call_site: u32) {
    let counters = &STATE.counters;
    if raw == 0 {
        count(&counters.empty);
    }
    add_plain(&counters.candidates, i64::from(raw));
    add_plain(&counters.duplicates, i64::from(m.duplicates));
    add_plain(&counters.unmapped, i64::from(m.unmapped));
    add_plain(&counters.created, i64::from(m.created));
    if m.moved != 0 || m.duplicates != 0 {
        add_plain(&counters.reordered, 1);
    }
    if call_site == site::SPACE {
        add_plain(&counters.space_candidates, i64::from(raw));
        if m.moved != 0 {
            add_plain(&counters.space_reordered, 1);
        }
    }
    let armed_mode = STATE.install.mode.get();
    if armed_mode == mode::SORT {
        count(&counters.applied);
    } else {
        count(&counters.observed);
    }
    let scope = c_api::script_scope();
    let tick = gate::tick();
    let ordinal = compute_ordinal(tick, scope);
    let row = FindRow {
        tick,
        scope,
        ordinal,
        set: m.set,
        native: m.native,
        raw,
        duplicates: m.duplicates,
        unmapped: m.unmapped,
        count: m.count,
        moved: m.moved,
        mode: armed_mode as u8,
        site: call_site as u8,
        ..FindRow::ZERO
    };
    log_row(row, c_api::script_name());
}
