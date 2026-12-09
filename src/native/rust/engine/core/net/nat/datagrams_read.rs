//! The input side: an NGNAT datagram split and dispatched; relay replies (SEEN, FSEEN, PEER, WAIT, GONE) only from
//! the relay's two ports under the rendezvous key; peer messages (PROBE, ACK, CLOSE) under the pair key from an
//! address that may be a candidate. Every failed check is a silent drop.
use x4::CText;

use super::c_api::Sender;
use super::candidates_resolve::{candidate_add, candidate_ok, pair_unpunchable, relay, valid_add, wanted};
use super::macs_verify::verify;
use super::requests_write::send_peer_message;
use super::texts_decode::{Fields, decode_addr, decode_hex, decode_nonce, decode_uint, split};
use super::types::{
    Addr, CAND_LAN, CAND_MAPPED, CAND_PRFLX, CAND_PUBLIC, Core, FILTER_NAMES, FILTER_UNKNOWN, MAP_UNKNOWN,
    MAPPING_NAMES, NONCES, PEER_ASKING, PEER_DIRECT, PEER_OFF, PEER_PROBING, PEER_RELAY, PEERS_MAX, SEEN,
    SEQ_MAX,
};

/// Reads one datagram (C's nat_core_input): false when it is not NGNAT (the caller's own traffic), true when it is
/// (handled or refused here, also when closed).
pub fn read_datagram(n: &mut Core, now: u64, from: Addr, data: &[u8], send: &Sender) -> bool {
    if data.len() < 6 || &data[..6] != b"NGNAT|" {
        return false;
    }
    let mut m = Fields::EMPTY;
    if n.closed != 0 || !split(data, &mut m) {
        return true;
    }
    let kind = m.field(2);
    if matches!(kind, b"SEEN" | b"FSEEN" | b"PEER" | b"WAIT" | b"GONE") {
        if (from == n.cfg.server[0] || from == n.cfg.server[1]) && verify(data, &n.rkey) {
            read_rendezvous(n, &m, from, now);
        }
    } else if matches!(kind, b"PROBE" | b"ACK" | b"CLOSE") {
        read_peer(n, &m, data, from, now, send);
    }
    true
}

/// A relay reply addressed to this client and to a request it sent (C's nat_on_rendezvous).
fn read_rendezvous(n: &mut Core, m: &Fields, from: Addr, now: u64) {
    if m.n < 7 {
        return;
    }
    let Some(slot) = decode_uint(m.field(3), u64::from(PEERS_MAX)) else {
        return;
    };
    if slot != u64::from(n.cfg.slot) || m.field(4) != instance_text(n) {
        return;
    }
    let Some(seq) = decode_uint(m.field(5), SEQ_MAX) else {
        return;
    };
    if seq == 0 || seq > n.seq {
        return;
    }
    match m.field(2) {
        b"SEEN" => {
            if m.n != 10 {
                return;
            }
            let Some(index) = decode_uint(m.field(6), 1) else {
                return;
            };
            let index = index as usize;
            if from != n.cfg.server[index] {
                return;
            }
            let Some(observed) = decode_addr(m.field(7)).filter(|a| a.ip != 0) else {
                return;
            };
            n.seen[index] = observed;
            n.seen_ok[index] = 1;
            if index == 0 && n.classified != 0 && seq >= n.final_hello_seq && n.registered == 0 {
                n.registered = 1;
                n.next_hello = now.wrapping_add(u64::from(n.cfg.refresh_ms));
            }
        }
        b"FSEEN" => {
            // The reply leaves the relay's second port, to which this socket never sent: arriving at all means
            // filtering does not depend on the port.
            if m.n == 7 && from == n.cfg.server[1] && n.alt_contacted == 0 {
                n.ftest_ok = 1;
            }
        }
        b"PEER" => {
            if from == n.cfg.server[0] {
                read_peer_info(n, m, now);
            }
        }
        _ => {}
    }
}

/// Own instance as hex text (C's instance_hex up to its 0).
fn instance_text(n: &Core) -> [u8; 16] {
    let mut text = [0u8; 16];
    for (to, &from) in text.iter_mut().zip(&n.instance_hex) {
        *to = from as u8;
    }
    text
}

/// A peer's candidates and pair key from the relay (C's nat_on_peer_info): only while asking; then punch, or RELAY.
fn read_peer_info(n: &mut Core, m: &Fields, now: u64) {
    let mut instance = [0u8; 8];
    let mut key = [0u8; 16];
    if m.n != 15 {
        return;
    }
    let Some(k) = decode_uint(m.field(6), u64::from(PEERS_MAX)) else {
        return;
    };
    if !wanted(n, k as u32) || !decode_hex(m.field(7), &mut instance) {
        return;
    }
    let (Some(public), Some(lan), Some(mapped)) =
        (decode_addr(m.field(10)), decode_addr(m.field(11)), decode_addr(m.field(12)))
    else {
        return;
    };
    if !decode_hex(m.field(13), &mut key) {
        return;
    }
    let mut map = MAP_UNKNOWN;
    for (i, name) in MAPPING_NAMES.iter().enumerate() {
        if m.field(8) == name.to_bytes() {
            map = i as u32;
        }
    }
    let mut filter = FILTER_UNKNOWN;
    for (i, name) in FILTER_NAMES.iter().enumerate() {
        if m.field(9) == name.to_bytes() {
            filter = i as u32;
        }
    }
    let k = k as usize;
    if n.peer[k].state != PEER_ASKING {
        return;
    }
    // The peer is still classifying: ask again (both sides then take the same decision).
    if (map == MAP_UNKNOWN || filter == FILTER_UNKNOWN)
        && now.wrapping_sub(n.peer[k].ask_since) < u64::from(n.cfg.classify_ms)
    {
        return;
    }
    let p = &mut n.peer[k];
    if p.keyed != 0 && p.instance != instance {
        p.nvalid = 0; // the peer restarted
        p.rtt_ms = 0;
    }
    p.instance = instance;
    p.key = key;
    p.keyed = 1;
    p.mapping = map;
    p.filter = filter;
    p.ncand = 0;
    p.selected = -1;
    if lan.ip != 0 {
        candidate_add(n, k, lan, CAND_LAN);
    }
    if mapped.ip != 0 {
        candidate_add(n, k, mapped, CAND_MAPPED);
    }
    if public.ip != 0 {
        candidate_add(n, k, public, CAND_PUBLIC);
    }
    let p = &n.peer[k];
    let lan_known = p.cand[..p.ncand as usize].iter().any(|c| c.kind == CAND_LAN);
    let (attempts_max, retry_ms, punch_ms) = (n.cfg.attempts_max, n.cfg.retry_ms, n.cfg.punch_ms);
    let unpunchable = pair_unpunchable(n.mapping, n.filter, map, filter);
    let own_mapped = n.cfg.mapped.ip;
    let p = &mut n.peer[k];
    p.attempts = p.attempts.wrapping_add(1);
    if p.ncand == 0 {
        let last = p.attempts >= attempts_max;
        relay(p, now, CText::of(c"no_candidates"), last, retry_ms);
        return;
    }
    if !lan_known && own_mapped == 0 && mapped.ip == 0 && unpunchable {
        relay(p, now, CText::of(c"unpunchable_nat_pair"), true, 0);
        return;
    }
    p.state = PEER_PROBING;
    p.punch_until = now.wrapping_add(u64::from(punch_ms));
    p.next_probe = now;
}

/// A message from slot k under the pair key (C's nat_on_peer): PROBE answered with ACK, ACK measured and maybe the
/// path chosen, CLOSE to RELAY.
fn read_peer(n: &mut Core, m: &Fields, data: &[u8], from: Addr, now: u64, send: &Sender) {
    if m.n != 9 {
        return;
    }
    let Some(k) = decode_uint(m.field(3), u64::from(PEERS_MAX)) else {
        return;
    };
    if !wanted(n, k as u32) {
        return;
    }
    let Some(to) = decode_uint(m.field(4), u64::from(PEERS_MAX)) else {
        return;
    };
    if to != u64::from(n.cfg.slot) {
        return;
    }
    let k = k as usize;
    let (mut instance, mut mine) = ([0u8; 8], [0u8; 8]);
    if n.peer[k].keyed == 0
        || !decode_hex(m.field(5), &mut instance)
        || instance != n.peer[k].instance
        || !decode_hex(m.field(6), &mut mine)
        || mine != n.cfg.instance
    {
        return;
    }
    let Some(value) = decode_nonce(m.field(7)) else {
        return;
    };
    if !candidate_ok(n, from, CAND_PRFLX) || !verify(data, &n.peer[k].key) {
        return;
    }
    match m.field(2) {
        b"PROBE" => read_probe(n, k, value, from, now, send),
        b"ACK" => read_ack(n, k, value, from, now),
        b"CLOSE" => {
            if n.peer[k].state != PEER_OFF {
                relay(&mut n.peer[k], now, CText::of(c"peer_closed"), true, 0);
            }
        }
        _ => {}
    }
}

/// A PROBE: a replay gets no answer; else recorded, the path kept alive, a RELAY not final punches again, and
/// while probing or direct it is answered with ACK.
fn read_probe(n: &mut Core, k: usize, value: u64, from: Addr, now: u64, send: &Sender) {
    let punch_ms = n.cfg.punch_ms;
    let p = &mut n.peer[k];
    if p.seen.contains(&value) {
        return; // a replay gets no answer
    }
    p.seen[p.seen_next as usize] = value;
    p.seen_next = (p.seen_next + 1) % SEEN;
    valid_add(p, from);
    if p.state == PEER_DIRECT && from == p.path {
        p.last_heard = now;
    }
    if p.state == PEER_RELAY && p.retry_at != u64::MAX {
        // The peer still punches (its rendezvous came later): punch again at once.
        p.state = PEER_PROBING;
        p.punch_until = now.wrapping_add(u64::from(punch_ms));
        p.next_probe = now;
        p.selected = -1;
    }
    if p.state == PEER_PROBING {
        candidate_add(n, k, from, CAND_PRFLX); // peer-reflexive
    }
    let state = n.peer[k].state;
    if state == PEER_PROBING || state == PEER_DIRECT {
        send_peer_message(n, k, b"ACK", value, from, send);
    }
}

/// An ACK of an outstanding nonce: the round trip, the address confirmed, and PROBING -> DIRECT or a better
/// candidate taken within the upgrade window.
fn read_ack(n: &mut Core, k: usize, value: u64, from: Addr, now: u64) {
    let Some(i) = n.peer[k].out.iter().take(NONCES as usize).position(|o| o.nonce == value) else {
        return;
    };
    let p = &mut n.peer[k];
    let sent = p.out[i].sent;
    p.out[i].nonce = 0;
    if p.state != PEER_PROBING && p.state != PEER_DIRECT {
        return;
    }
    p.acks_received = p.acks_received.wrapping_add(1);
    p.rtt_ms = now.wrapping_sub(sent) as u32;
    p.last_heard = now;
    valid_add(p, from);
    let mut c = candidate_add(n, k, from, CAND_PRFLX);
    let (upgrade_ms, keepalive_ms) = (n.cfg.upgrade_ms, n.cfg.keepalive_ms);
    let p = &mut n.peer[k];
    if c < 0 {
        for j in 0..p.ncand as usize {
            if p.cand[j].addr == from {
                c = j as i32;
            }
        }
    }
    let kind = if c >= 0 { p.cand[c as usize].kind } else { CAND_PRFLX };
    if c >= 0 {
        p.cand[c as usize].confirmed = 1;
    }
    let current = if p.selected >= 0 { p.cand[p.selected as usize].kind } else { 0 };
    if p.state == PEER_PROBING || (c >= 0 && kind > current && now < p.upgrade_until) {
        if p.state == PEER_PROBING {
            p.state = PEER_DIRECT;
            p.decided = 1;
            p.reason = CText::of(c"direct");
            p.attempts = 0;
            p.direct_since = now;
            p.upgrade_until = now.wrapping_add(u64::from(upgrade_ms));
            p.next_keepalive = now.wrapping_add(u64::from(keepalive_ms));
        }
        if c >= 0 && kind >= current {
            p.selected = c;
            p.path = from;
        } else if p.selected < 0 {
            p.path = from;
        }
    }
}
