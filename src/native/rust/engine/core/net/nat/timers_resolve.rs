//! The timers (C's nat_core_poll): classification (FTEST to P, then HELLO to P+1), registration HELLOs, then per
//! wanted slot in ascending order ASK, punch PROBEs, upgrade PROBEs and keep-alives; it answers when it is due next.
//! Every test is an unsigned difference of the caller's `now`, as C.
use x4::CText;

use super::c_api::Sender;
use super::candidates_resolve::{classify, relay, wanted};
use super::requests_write::{send_hello, send_probe, send_request};
use super::types::{Core, PEER_ASKING, PEER_DIRECT, PEER_OFF, PEER_PROBING, PEER_RELAY};

/// Runs every timer due at `now` and sends what is due (C's nat_core_poll): the next due time, u64::MAX when closed.
pub fn poll(n: &mut Core, now: u64, send: &Sender) -> u64 {
    if n.closed != 0 {
        return u64::MAX;
    }
    if n.started == 0 {
        n.started = 1;
        n.start_ms = now;
        n.classify_until = now.wrapping_add(u64::from(n.cfg.classify_ms));
        n.next_hello = now;
    }
    // Classification: first the filtering test (FTEST to P, FSEEN comes back from P+1), then the mapping test
    // (HELLO to P+1). In this order a HELLO to P+1 cannot have opened the filter that FSEEN has to pass.
    let filter_until = n.start_ms.wrapping_add(u64::from(n.cfg.classify_ms / 2));
    let filter_phase = n.ftest_ok == 0 && now < filter_until;
    if n.classified == 0
        && (now >= n.classify_until || (n.seen_ok[0] != 0 && n.seen_ok[1] != 0 && !filter_phase))
    {
        classify(n, now);
    }
    if now >= n.next_hello || (n.classified == 0 && !filter_phase && n.alt_contacted == 0) {
        send_hellos(n, now, filter_phase, filter_until, send);
    }
    let mut due = n.next_hello;
    if n.classified == 0 {
        due = due.min(n.classify_until);
    }
    for k in 1..=n.cfg.clients {
        if wanted(n, k) {
            due = poll_peer(n, k as usize, now, due, send);
        }
    }
    due
}

/// The HELLOs due: while classifying to P (until seen), FTEST in the filter phase, else once to P+1; once
/// classified to P, every hello_ms until registered (or ask_timeout), then every refresh_ms.
fn send_hellos(n: &mut Core, now: u64, filter_phase: bool, filter_until: u64, send: &Sender) {
    if n.classified == 0 {
        if n.seen_ok[0] == 0 {
            send_hello(n, 0, send);
        }
        if filter_phase {
            send_request(n, 0, b"FTEST", None, send);
        } else if n.seen_ok[1] == 0 {
            n.alt_contacted = 1;
            send_hello(n, 1, send);
        }
        n.next_hello = now.wrapping_add(u64::from(n.cfg.hello_ms));
        if filter_phase && filter_until < n.next_hello {
            n.next_hello = filter_until;
        }
    } else {
        send_hello(n, 0, send);
        if n.registered == 0 && n.final_hello_seq == 0 {
            n.final_hello_seq = n.seq;
        }
        // An unreachable relay is asked less often once the peers have been told RELAY.
        let slow = n.registered != 0 || now.wrapping_sub(n.start_ms) >= u64::from(n.cfg.ask_timeout_ms);
        n.next_hello = now.wrapping_add(u64::from(if slow { n.cfg.refresh_ms } else { n.cfg.hello_ms }));
    }
}

/// One wanted slot's timers (the loop body of C's nat_core_poll): the new due time.
fn poll_peer(n: &mut Core, k: usize, now: u64, mut due: u64, send: &Sender) -> u64 {
    let c = n.cfg;
    if n.peer[k].state == PEER_OFF && n.classified != 0 && n.seen_ok[0] != 0 {
        let p = &mut n.peer[k];
        p.state = PEER_ASKING;
        p.ask_since = now;
        p.next_ask = now;
    }
    if n.peer[k].state == PEER_OFF {
        if now.wrapping_sub(n.start_ms) >= u64::from(c.ask_timeout_ms) {
            let p = &mut n.peer[k];
            p.attempts = p.attempts.wrapping_add(1);
            let last = p.attempts >= c.attempts_max;
            relay(p, now, CText::of(c"no_rendezvous"), last, c.retry_ms);
        } else {
            due = due.min(n.start_ms.wrapping_add(u64::from(c.ask_timeout_ms)));
        }
    }
    if n.peer[k].state == PEER_RELAY && now >= n.peer[k].retry_at {
        let p = &mut n.peer[k];
        p.state = PEER_ASKING;
        p.ask_since = now;
        p.next_ask = now;
        n.next_hello = now;
        due = now;
    }
    if n.peer[k].state == PEER_ASKING {
        due = poll_asking(n, k, now, due, send);
    }
    if n.peer[k].state == PEER_PROBING {
        if now >= n.peer[k].punch_until {
            let p = &mut n.peer[k];
            let last = p.attempts >= c.attempts_max;
            relay(p, now, CText::of(c"punch_timeout"), last, c.retry_ms);
        } else {
            if now >= n.peer[k].next_probe {
                for i in 0..n.peer[k].ncand as usize {
                    let to = n.peer[k].cand[i].addr;
                    send_probe(n, k, to, now, send);
                }
                n.peer[k].next_probe = now.wrapping_add(u64::from(c.probe_ms));
            }
            due = due.min(n.peer[k].next_probe.min(n.peer[k].punch_until));
        }
    }
    if n.peer[k].state == PEER_DIRECT {
        if now.wrapping_sub(n.peer[k].last_heard) >= u64::from(c.dead_ms) {
            let p = &mut n.peer[k];
            p.paths_lost = p.paths_lost.wrapping_add(1);
            p.attempts = 0;
            relay(p, now, CText::of(c"path_lost"), false, c.keepalive_fast_ms);
            return due.min(p.retry_at);
        }
        due = poll_direct(n, k, now, due, send);
    }
    let p = &n.peer[k];
    if p.state == PEER_RELAY && p.retry_at != u64::MAX {
        due = due.min(p.retry_at);
    }
    due
}

/// ASK every ask_ms until ask_timeout, then RELAY "peer_not_registered".
fn poll_asking(n: &mut Core, k: usize, now: u64, mut due: u64, send: &Sender) -> u64 {
    let c = n.cfg;
    if now.wrapping_sub(n.peer[k].ask_since) >= u64::from(c.ask_timeout_ms) {
        let p = &mut n.peer[k];
        p.attempts = p.attempts.wrapping_add(1);
        let last = p.attempts >= c.attempts_max;
        relay(p, now, CText::of(c"peer_not_registered"), last, c.retry_ms);
    } else if now >= n.peer[k].next_ask {
        let mut extra = [0u8; 12];
        let count = {
            let mut row = x4::Row::begin(&mut extra);
            row.append_uint(k as u32);
            row.length()
        };
        send_request(n, 0, b"ASK", Some(super::texts_encode::written(&extra, count)), send);
        n.peer[k].next_ask = now.wrapping_add(u64::from(c.ask_ms));
    }
    let p = &n.peer[k];
    if p.state == PEER_ASKING {
        due = due.min(p.next_ask.min(p.ask_since.wrapping_add(u64::from(c.ask_timeout_ms))));
    }
    due
}

/// A direct path: better unconfirmed candidates probed within the upgrade window, keep-alives (fast while quiet).
fn poll_direct(n: &mut Core, k: usize, now: u64, mut due: u64, send: &Sender) -> u64 {
    let c = n.cfg;
    // Better candidates (LAN, mapped) confirmed shortly after the first path take over.
    if now < n.peer[k].upgrade_until && now >= n.peer[k].next_probe {
        let p = &n.peer[k];
        let current = if p.selected >= 0 { p.cand[p.selected as usize].kind } else { 0 };
        for i in 0..n.peer[k].ncand as usize {
            let cand = n.peer[k].cand[i];
            if cand.kind > current && cand.confirmed == 0 {
                send_probe(n, k, cand.addr, now, send);
            }
        }
        n.peer[k].next_probe = now.wrapping_add(u64::from(c.probe_ms));
    }
    if now >= n.peer[k].next_keepalive {
        let path = n.peer[k].path;
        send_probe(n, k, path, now, send);
        // Quiet path: check consent every keepalive_fast_ms until dead_ms.
        let quiet = now.wrapping_sub(n.peer[k].last_heard) >= u64::from(c.keepalive_ms);
        n.peer[k].next_keepalive =
            now.wrapping_add(u64::from(if quiet { c.keepalive_fast_ms } else { c.keepalive_ms }));
    }
    let p = &n.peer[k];
    due = due.min(p.next_keepalive.min(p.last_heard.wrapping_add(u64::from(c.dead_ms))));
    if now < p.upgrade_until {
        due = due.min(p.next_probe.min(p.upgrade_until));
    }
    due
}
