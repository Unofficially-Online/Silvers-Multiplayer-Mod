//! Exchange the latest ready take with each client. Only a complete admission can move the release.
use x4::{CText, Row};

use super::c_api as c;
use super::types::{ASYNC, CLIENTS, REPORT_BYTES};

/// Both directions of the agreement require the installed async gate.
fn enabled() -> bool {
    c::agreed.get() != 0 && c::mode.get() == ASYNC && c::installed.get() != 0 && c::lock_ready() != 0
}

/// Encode the most recent ready take in little-endian byte order.
pub fn report(out: &mut [u8]) -> i32 {
    if !enabled() || out.len() < 2 * REPORT_BYTES + 1 {
        return 0;
    }
    let (waiting, ready) = c::locked(|| (c::ag_take.get(), c::ready_take.get()));
    if waiting == 0 || ready < waiting || ready > u64::from(u32::MAX) {
        return 0;
    }
    let mut row = Row::begin(out);
    for byte in (ready as u32).to_le_bytes() {
        row.append_hex_digits(u32::from(byte), 2);
    }
    c::agree_reports.set(c::agree_reports.get().wrapping_add(1));
    row.end()
}

/// The wire permits lowercase hexadecimal only.
fn digit(byte: u8) -> Option<u8> {
    match byte {
        b'0'..=b'9' => Some(byte - b'0'),
        b'a'..=b'f' => Some(byte - b'a' + 10),
        _ => None,
    }
}

/// Require one section per slot, including explicit empty sections.
fn parse(payload: &[u8], count: usize) -> Option<[Option<u64>; CLIENTS as usize]> {
    let mut reports = [None; CLIENTS as usize];
    let mut sections = payload.split(|&b| b == b',');
    for take in &mut reports[..count] {
        let bytes = sections.next()?;
        if bytes.is_empty() {
            continue;
        }
        if bytes.len() != 2 * REPORT_BYTES {
            return None;
        }
        let mut word = [0; REPORT_BYTES];
        for (out, pair) in word.iter_mut().zip(bytes.chunks_exact(2)) {
            *out = digit(pair[0])? << 4 | digit(pair[1])?;
        }
        *take = Some(u64::from(u32::from_le_bytes(word)));
    }
    sections.next().is_none().then_some(reports)
}

/// Count a covered take even if its earlier deadline already makes shortening unnecessary.
fn complete(tick: u64, take: u64, silent: u32) {
    let release = if tick > take { tick } else { take.wrapping_add(1) };
    if c::active.get() != 0
        && c::background.get() != 0
        && c::snapped.get() != 0
        && c::take.get() == take
        && release < c::release_tick.get()
    {
        c::release_tick.set(release);
        c::delay.set(release.wrapping_sub(c::take.get()));
    }
    let wait = release.wrapping_sub(take);
    c::agreements.set(c::agreements.get().wrapping_add(1));
    c::agree_wait.set(c::agree_wait.get().wrapping_add(wait));
    if wait > c::agree_max_wait.get() {
        c::agree_max_wait.set(wait);
    }
    if silent != 0 {
        c::agree_unheard.set(c::agree_unheard.get().wrapping_add(1));
    }
    c::ag_take.set(0);
}

/// Update even silent slots, but only playing clients take part in deciding the release.
fn admit(tick: u64, reports: &[Option<u64>], silent: u32) {
    let all = (1u32 << reports.len()) - 1;
    let silent = silent & all;
    c::agree_admissions.set(c::agree_admissions.get().wrapping_add(1));
    for (slot, &report) in reports.iter().enumerate() {
        if let Some(value) = report
            && (c::seen(slot) == 0 || value > c::ready(slot))
        {
            c::set_ready(slot, value);
            c::mark_seen(slot);
        }
    }
    c::agree_silent.set(silent);
    let take = c::ag_take.get();
    if take == 0 || silent == all {
        return;
    }
    if (0..reports.len()).all(|i| silent >> i & 1 != 0 || (c::seen(i) != 0 && c::ready(i) >= take)) {
        complete(tick, take, silent);
    }
}

/// Validate every section before locking. A short receipt still applies the admission.
pub fn agree(tick: u64, clients: u32, payloads: CText, silent: u32, out: &mut [u8]) -> i32 {
    if !enabled() || payloads.is_null() || !(1..=CLIENTS).contains(&clients) {
        return 0;
    }
    let count = clients as usize;
    let Some(reports) = payloads.bytes().and_then(|bytes| parse(bytes, count)) else {
        return 0;
    };
    c::locked(|| admit(tick, &reports[..count], silent));
    Row::begin(out).append_text("NMA_1").end()
}
