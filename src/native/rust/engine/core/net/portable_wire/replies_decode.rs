//! Parse only complete replies addressed to this fixture and this slot.
use super::types::{Identity, LAST_TICK, Reply};

/// A canonical decimal field ends with a separator or the end of the message.
pub fn number(mut input: impl FnMut(usize) -> u8) -> Option<(u32, usize)> {
    let mut n = 0;
    let mut used = 0;
    loop {
        let byte = input(used);
        if !byte.is_ascii_digit() {
            return (used > 0 && matches!(byte, 0 | b'|')).then_some((n, used));
        }
        if used > 0 && n == 0 {
            return None;
        }
        n = 10 * n + u32::from(byte - b'0');
        if n > LAST_TICK + 1 {
            return None;
        }
        used += 1;
    }
}

/// Unrelated packets and wrong versions are ignored before checking the payload for NULs.
fn addressed<'a>(packet: &'a [u8], who: &Identity<'_>) -> Option<(&'a [u8], &'a [u8])> {
    let end = packet.iter().position(|&b| b == b'|')?;
    let (kind, tail) = packet.split_at(end);
    if !matches!(kind, b"NGPGO" | b"NGPSTOP" | b"NGPCLOSED") {
        return None;
    }
    let tail = tail.strip_prefix(b"|1|")?.strip_prefix(who.token)?;
    let body = tail.strip_prefix(&[b'|', b'0' + who.slot as u8, b'|'])?;
    Some((kind, body))
}

/// STOP carries an explicit failure flag, and a successful stop is valid only on the last tick.
fn stop(received: u32, tail: &[u8], tick: u32, limit: u32) -> Reply {
    if !matches!(tail, b"|0" | b"|1") {
        return Reply::Invalid;
    }
    match received.cmp(&tick) {
        core::cmp::Ordering::Less => Reply::Ignore,
        core::cmp::Ordering::Greater => Reply::Invalid,
        core::cmp::Ordering::Equal if tail == b"|1" => Reply::Failed,
        core::cmp::Ordering::Equal if tick == limit => Reply::Stop,
        core::cmp::Ordering::Equal => Reply::Invalid,
    }
}

/// A stale grant is harmless. A future grant or one beyond the configured window is invalid.
pub fn decode(packet: &[u8], who: &Identity<'_>, tick: u32, limit: u32, draining: bool) -> Reply {
    let Some((kind, body)) = addressed(packet, who) else {
        return Reply::Ignore;
    };
    if body.contains(&0) {
        return Reply::Invalid;
    }
    let Some((received, used)) = number(|i| body.get(i).copied().unwrap_or(0)) else {
        return Reply::Invalid;
    };
    let tail = &body[used..];
    match kind {
        b"NGPGO" if tail != b"|00000000|00000000" => Reply::Invalid,
        b"NGPGO" if draining || received < tick + 1 => Reply::Ignore,
        b"NGPGO" if received == tick + 1 && tick < limit => Reply::Go,
        b"NGPCLOSED" if !tail.is_empty() => Reply::Invalid,
        b"NGPCLOSED" if draining && received == tick => Reply::Closed,
        b"NGPCLOSED" => Reply::Ignore,
        b"NGPSTOP" => stop(received, tail, tick, limit),
        _ => Reply::Invalid,
    }
}
