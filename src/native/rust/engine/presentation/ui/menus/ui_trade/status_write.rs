//! The two rows: UITRADE_1 (every slot faction's balance; every client reads the same world, so a trade on one
//! client only is a mismatch) and UI_TRADE_STATUS.
use x4::{AtomicI64, Ordering, Row};

use super::c_api;
use super::factions_read::{balance, slot_faction};
use super::state::STATE;
use super::types::{Balance, HOOKS, PLAYER_SLOTS};

/// UITRADE_1:<slot 1 faction balance>,<slot 2>,... in cents, x without a faction, n without an account
/// (uitrade_frame_text).
pub fn frame_text(row: &mut Row<'_>) {
    row.append_text("UITRADE_1:");
    let mut k = 1u32;
    while row.fits() && !row.is_empty() && k <= c_api::slot_count() && k <= PLAYER_SLOTS {
        let found = slot_faction(k).map_or(Balance::Unread, balance);
        row.append_text(if k > 1 { "," } else { "" });
        match found {
            Balance::Cents(cents) => row.append_i64(cents),
            Balance::NoAccount => row.append_text("n"),
            Balance::Unread => row.append_text("x"),
        };
        k += 1;
    }
}

/// A counter's value.
fn count(counter: &AtomicI64) -> i64 {
    counter.load(Ordering::SeqCst)
}

/// The UI_TRADE_STATUS row (uitrade_status).
pub fn status(row: &mut Row<'_>) {
    let counters = &STATE.counters;
    row.ctext("ui_trade", STATE.stage.get())
        .ctext("why", STATE.why.get())
        .uint("hooks", HOOKS)
        .int("installed", STATE.installed.get())
        .int("restored", STATE.restored.get())
        .i64("captured", count(&counters.captured))
        .i64("refused", count(&counters.refused))
        .i64("passed", count(&counters.passed))
        .i64("runs", count(&counters.runs))
        .i64("skipped", count(&counters.skipped))
        .key("scopes")
        .append_i64(count(&counters.scopes))
        .append_text("/")
        .append_i64(count(&counters.scope_same))
        .append_text("/")
        .append_i64(count(&counters.scope_refused))
        .i64("accounts", STATE.accounts_made.get());
}
