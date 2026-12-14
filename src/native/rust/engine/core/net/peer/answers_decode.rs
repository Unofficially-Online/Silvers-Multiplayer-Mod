//! The relay's answers to NGPHELLO: `NGPREFUSE|1|<token>|<slot>|off` or `|mismatch` (relay only), or
//! `NGPADDR|1|<token>|<slot>|<m>|<last>|<a.b.c.d:port>` once per player, canonical decimals only.
use x4::Row;
use x4::net::SocketAddress;

use super::c_api::{clients, decode_decimal, own_slot, session_token};
use super::routes_resolve::resolve_routes;
use super::state::STATE;
use super::types::{CLIENTS, HEAD_BYTES, LINKS_ACTIVE, LINKS_HELLO, LINKS_REFUSED, VERSION};

/// Reads "a.b.c.d:port" filling all of `s` (C's peer_parse_address): each octet <= 255, the port 1..65535, both
/// canonical; None when malformed.
pub fn decode_address(s: &[u8]) -> Option<SocketAddress> {
    let n = s.len();
    let mut at = 0;
    let mut ip = 0u32;
    let mut value = 0u64;
    for i in 0..4 {
        let digits = decode_decimal(&s[at..], &mut value);
        if digits == 0 || value > 255 {
            return None;
        }
        at += digits;
        ip = (ip << 8) | value as u32;
        if at >= n || s[at] != if i < 3 { b'.' } else { b':' } {
            return None;
        }
        at += 1;
    }
    let digits = decode_decimal(&s[at..], &mut value);
    if digits == 0 || at + digits != n || value == 0 || value > 65535 {
        return None;
    }
    Some(SocketAddress::ipv4(ip, value as u16))
}

/// Takes a relay answer while saying hello (C's peer_relay_answer): REFUSED on a refusal; on the address book
/// every other player's address pending, the last tick, ACTIVE and a first route pass; else counted dropped.
pub fn decode_answer(text: &[u8]) {
    if STATE.links.get() != LINKS_HELLO {
        return;
    }
    let n = text.len();
    let mut head = [0u8; HEAD_BYTES];
    let h = encode_head(&mut head, "NGPREFUSE|", None);
    if h > 0 && n > h as usize && starts_with_head(text, &head, h) {
        let rest = &text[h as usize..];
        if rest == b"off" || rest == b"mismatch" {
            STATE.links.set(LINKS_REFUSED);
        } else {
            STATE.dropped.bump();
        }
        return;
    }
    let h = encode_head(&mut head, "NGPADDR|", Some(STATE.window.get()));
    if h <= 0 || n <= h as usize || !starts_with_head(text, &head, h) {
        STATE.dropped.bump();
        return;
    }
    match decode_book(text, h as usize) {
        Some((last, book)) => take_book(last, &book),
        None => STATE.dropped.bump(),
    }
}

/// Writes `<kind>1|<token>|<slot>|` and, for the address book, `<m>|` into `head` (C's snprintf into char[96]).
fn encode_head(head: &mut [u8; HEAD_BYTES], kind: &str, window: Option<i32>) -> i32 {
    let mut row = Row::begin(head);
    row.append_text(kind).append_uint(VERSION).append_text("|").append_ctext(session_token());
    row.append_text("|").append_uint(own_slot()).append_text("|");
    if let Some(m) = window {
        row.append_int(m).append_text("|");
    }
    row.length()
}

/// True when `text` starts with the head's `h` bytes (a head past its buffer cannot occur: the token has 32
/// characters).
fn starts_with_head(text: &[u8], head: &[u8; HEAD_BYTES], h: i32) -> bool {
    head.get(..h as usize).is_some_and(|head| text.starts_with(head))
}

/// The last tick and one address per player after the head at `at`, the last one ending the text exactly.
fn decode_book(text: &[u8], mut at: usize) -> Option<(u64, [SocketAddress; CLIENTS])> {
    let n = text.len();
    let clients = clients();
    let mut last = 0u64;
    let digits = decode_decimal(&text[at..], &mut last);
    if digits == 0 || at + digits >= n || text[at + digits] != b'|' {
        return None;
    }
    at += digits + 1;
    let mut book = [SocketAddress::ZERO; CLIENTS];
    // The gate allows at most CLIENTS players: the book cannot overflow.
    for (i, entry) in book.iter_mut().enumerate().take(clients as usize) {
        let mut end = at;
        while end < n && text[end] != b'|' {
            end += 1;
        }
        let ends_right = if (i as u32) + 1 < clients { end < n } else { end == n };
        *entry = decode_address(&text[at..end]).filter(|_| ends_right)?;
        at = end + 1;
    }
    Some((last, book))
}

/// Takes the address book: every other player's address pending a route, the last tick, ACTIVE, a route pass.
fn take_book(last: u64, book: &[SocketAddress; CLIENTS]) {
    let mut advertised = STATE.advertised.get();
    let mut pending = STATE.pending.get();
    for (i, address) in book.iter().enumerate().take(clients() as usize) {
        if i as u32 + 1 != own_slot() {
            advertised[i] = *address;
            pending |= 1u32 << i;
        }
    }
    STATE.advertised.set(advertised);
    STATE.pending.set(pending);
    STATE.last_tick.set(last);
    STATE.links.set(LINKS_ACTIVE);
    resolve_routes();
}
