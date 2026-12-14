//! The hold (C's nlh_hold): a call in one of this client's own phases that the original would refresh is kept
//! from running, as the original returns when the controller is current; the walk refreshes it at the step's
//! time.
use x4::{Address, CText, Ordering, Row};

use super::before_read::read_before;
use super::c_api;
use super::rows_write::{frames_write, row_kind, text_of};
use super::state::STATE;
use super::types::{Before, FRAMES_BYTES, LOG_PREFIX, ROW_BYTES, ROWS, SCOPE_NAMES, Scope, TEXT_BYTES};

/// What the hold made of one call (None: `scope` is no phase; the original's test was not read).
pub struct Held {
    /// The original's test as read.
    pub before: Before,
    /// The call is held: counted, its row kept.
    pub held: bool,
}

/// The hold's answer for X4's refresh of controller `nav` in phase `scope` at `tick` from `caller` (9.00
/// RVA): held when the original would refresh; counted, and a new (owner, caller) pair keeps a row.
pub fn hold(
    nav: Address,
    scope: Scope,
    sel: u32,
    have_now: bool,
    now: f64,
    tick: u64,
    caller: usize,
) -> Option<Held> {
    if scope == Scope::NONE || scope > Scope::VIEW {
        return None;
    }
    let before = read_before(nav, sel, have_now, now);
    if !before.would_refresh() {
        return Some(Held { before, held: false });
    }
    count(&before, scope, tick);
    let mut frames = [0u8; FRAMES_BYTES];
    let mut row = [0u8; ROW_BYTES];
    if is_new_pair(before.owner, caller) {
        frames_write(&mut frames);
        keep_row(&mut row, &before, scope, tick, caller, text_of(&frames));
    }
    let watch = &STATE.watch;
    let (from, to, owner_only) = (watch.from.get(), watch.to.get(), watch.owner_only.get());
    if watch.watching.load(Ordering::Relaxed) != 0
        && to != 0
        && tick >= from
        && tick <= to
        && (owner_only == 0 || before.owner == owner_only)
    {
        if owner_only != 0 && frames[0] == 0 {
            frames_write(&mut frames);
        }
        let mut text = Row::begin(&mut row);
        let scope_name = SCOPE_NAMES[scope.value() as usize];
        let kind = CText::of(c"NAV_REFRESH");
        row_kind(&mut text, kind, tick, 1, caller, &before, 0, true, scope_name, text_of(&frames));
        match text.end() {
            0 => {
                watch.dropped.fetch_add(1, Ordering::SeqCst);
            }
            n => c_api::watch_append(&row, n),
        }
    }
    Some(Held { before, held: true })
}

/// The counts of a held call: calls, distinct ticks, the first and last owner, calls by phase.
fn count(before: &Before, scope: Scope, tick: u64) {
    let hold = &STATE.hold;
    let first = hold.held.get() == 0;
    hold.held.bump();
    if first {
        hold.first_tick.set(tick);
        hold.first_owner.set(before.owner);
    }
    if hold.ticks.get() == 0 || tick != hold.tick_last.get() {
        hold.ticks.bump();
        hold.tick_last.set(tick);
    }
    hold.last_owner.set(before.owner);
    hold.scopes.bump_at(scope.value() as usize - 1);
}

/// Whether (owner, caller) is a new pair with room among the first ROWS; a new one is kept.
fn is_new_pair(owner: u64, caller: usize) -> bool {
    let hold = &STATE.hold;
    let pairs = hold.pairs.get() as usize;
    let known = (0..pairs).any(|i| hold.pair_owner.at(i) == owner && hold.pair_caller.at(i) == caller);
    if known || pairs >= ROWS {
        return false;
    }
    hold.pair_owner.set_at(pairs, owner);
    hold.pair_caller.set_at(pairs, caller);
    hold.pairs.bump();
    true
}

/// The hold's NAV_LOCAL_HOLD row for the probe, without the log's prefix and the CRLF, '\n' added; only if it
/// fits.
fn keep_row(
    row: &mut [u8; ROW_BYTES],
    before: &Before,
    scope: Scope,
    tick: u64,
    caller: usize,
    frames: &[u8],
) {
    let mut text = Row::begin(row);
    let scope_name = SCOPE_NAMES[scope.value() as usize];
    row_kind(&mut text, CText::of(c"NAV_LOCAL_HOLD"), tick, 1, caller, before, 0, true, scope_name, frames);
    let n = text.end() as usize;
    let body = n.saturating_sub(LOG_PREFIX.len() + 2);
    let hold = &STATE.hold;
    let used = hold.text_used.get();
    if body == 0 || used + body + 1 > TEXT_BYTES {
        return;
    }
    hold.text.with_mut(|text| {
        for (to, &from) in text[used..used + body].iter_mut().zip(&row[LOG_PREFIX.len()..]) {
            *to = from as core::ffi::c_char;
        }
        text[used + body] = b'\n' as core::ffi::c_char;
    });
    hold.text_used.set(used + body + 1);
}
