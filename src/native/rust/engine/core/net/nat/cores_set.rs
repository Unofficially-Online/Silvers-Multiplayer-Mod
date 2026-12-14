//! The core's life: the default configuration, init (checked; a refused core stays closed and answers RELAY), a
//! record that arrived over the direct path, a new port mapping, and the close (CLOSE to the peers, BYE to the
//! relay).
use x4::CText;

use super::c_api::Sender;
use super::candidates_resolve::wanted;
use super::macs_compute::{hmac, next_nonce};
use super::requests_write::{send_peer_message, send_request};
use super::texts_decode::decode_hex;
use super::texts_encode::encode_hex;
use super::types::{Addr, Config, Core, PEER_DIRECT, PEER_PROBING, PEERS_MAX};

/// The default configuration (C's nat_config_defaults; c_api.rs zeroes the record first, as C's memset).
pub fn set_defaults(c: &mut Config) {
    c.slot = 0;
    c.clients = 0;
    c.token = [0; 33];
    c.instance = [0; 8];
    c.server = [Addr::NONE; 2];
    c.lan = Addr::NONE;
    c.mapped = Addr::NONE;
    c.want = 0;
    c.share_lan = 1;
    c.allow_loopback = 0;
    c.hello_ms = 250;
    c.classify_ms = 2000;
    c.ask_ms = 250;
    c.ask_timeout_ms = 15000;
    c.probe_ms = 100;
    c.punch_ms = 6000;
    c.upgrade_ms = 600;
    c.keepalive_ms = 15000;
    c.keepalive_fast_ms = 1000;
    c.dead_ms = 30000;
    c.retry_ms = 30000;
    c.refresh_ms = 30000;
    c.attempts_max = 3;
}

/// Checks `c` and takes it (C's nat_core_init; c_api.rs zeroes `n` first, it stays closed on a refusal): None, or
/// the refusal "slot", "token", "server", "instance" or "timing".
pub fn init(n: &mut Core, c: &Config) -> Option<CText> {
    n.closed = 1;
    if c.clients < 2 || c.clients > PEERS_MAX || c.slot < 1 || c.slot > c.clients {
        return Some(CText::of(c"slot"));
    }
    let token_length = c.token.iter().position(|&b| b == 0).unwrap_or(c.token.len()); // C's strlen
    let mut token = [0u8; 32];
    for (to, &from) in token.iter_mut().zip(&c.token) {
        *to = from as u8;
    }
    let mut decoded = [0u8; 16];
    if token_length != 32 || !decode_hex(&token[..token_length.min(32)], &mut decoded) {
        return Some(CText::of(c"token"));
    }
    if c.server.iter().any(|s| s.ip == 0 || s.port == 0) || c.server[0] == c.server[1] {
        return Some(CText::of(c"server"));
    }
    if c.instance == [0; 8] {
        return Some(CText::of(c"instance"));
    }
    if c.hello_ms == 0
        || c.ask_ms == 0
        || c.probe_ms == 0
        || c.punch_ms == 0
        || c.keepalive_ms == 0
        || c.keepalive_fast_ms == 0
        || c.dead_ms == 0
        || c.retry_ms == 0
        || c.refresh_ms == 0
        || c.dead_ms <= c.keepalive_fast_ms
    {
        return Some(CText::of(c"timing"));
    }
    n.cfg = *c;
    let mask = ((1u32 << (c.clients + 1)) - 2) & !(1u32 << c.slot);
    if n.cfg.want == 0 {
        n.cfg.want = mask;
    }
    n.cfg.want &= mask;
    encode_hex(&c.instance, &mut n.instance_hex);
    n.rkey = hmac(&token, b"NGNAT|1|rendezvous");
    n.closed = 0;
    None
}

/// The link layer received an authenticated record from slot k over the direct path (C's nat_core_alive).
pub fn set_alive(n: &mut Core, k: u32, now: u64) {
    if wanted(n, k) && n.peer[k as usize].state == PEER_DIRECT && now > n.peer[k as usize].last_heard {
        n.peer[k as usize].last_heard = now;
    }
}

/// A port mapping appeared, changed or was lost (ip 0): advertised at once (C's nat_core_set_mapped).
pub fn set_mapped(n: &mut Core, mapped: Addr, now: u64) {
    if n.closed != 0 || n.cfg.mapped == mapped {
        return;
    }
    n.cfg.mapped = mapped;
    if n.started != 0 {
        n.next_hello = now;
    }
}

/// Session end (C's nat_core_close): CLOSE to direct peers (to every candidate of keyed probing ones), BYE to the
/// relay once it saw this socket, then closed.
pub fn close(n: &mut Core, send: &Sender) {
    if n.closed != 0 {
        return;
    }
    for k in 1..=n.cfg.clients {
        let ku = k as usize;
        let state = n.peer[ku].state;
        if !(wanted(n, k) && n.peer[ku].keyed != 0 && (state == PEER_DIRECT || state == PEER_PROBING)) {
            continue;
        }
        if state == PEER_DIRECT {
            let nonce = next_nonce(n);
            let path = n.peer[ku].path;
            send_peer_message(n, ku, b"CLOSE", nonce, path, send);
        } else {
            for i in 0..n.peer[ku].ncand as usize {
                let nonce = next_nonce(n);
                let to = n.peer[ku].cand[i].addr;
                send_peer_message(n, ku, b"CLOSE", nonce, to, send);
            }
        }
    }
    if n.seen_ok[0] != 0 {
        send_request(n, 0, b"BYE", None, send);
    }
    n.closed = 1;
}
