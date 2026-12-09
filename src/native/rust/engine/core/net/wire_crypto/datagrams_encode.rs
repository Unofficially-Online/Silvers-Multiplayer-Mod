//! Sealed datagrams written: "X4C1" channel sender receiver generation counter(LE) | ciphertext | tag.
use x4::crypto::{self, AeadContext};

use super::bytes_encode::write_le64;
use super::keys_compute::compute_subkey;
use super::types::{HEADER_BYTES, KEY_BYTES, Key, OVERHEAD_BYTES, PLAIN_MAX, SID_BYTES, Tx};

/// The 16-byte header of `counter` under `k` into `h[0..16]` (C's wc_header).
pub fn write_header(h: &mut [u8], k: &Key, counter: u64) {
    h[..4].copy_from_slice(b"X4C1");
    h[4] = k.channel;
    h[5] = k.sender;
    h[6] = k.receiver;
    h[7] = k.generation;
    write_le64(&mut h[8..], counter);
}

/// Seals `plain` with the stream's next counter into `out`: plain.len() + 32 bytes, or 0 refused with nothing
/// consumed (C's wc_seal; `t`, `sid`, `out` None = C's NULL; `plain` None = NULL with `n`, read only if n > 0).
pub fn encode_seal(
    t: Option<&mut Tx>,
    sid: Option<&[u8; SID_BYTES]>,
    plain: Option<&[u8]>,
    n: usize,
    out: Option<&mut [u8]>,
) -> usize {
    let (Some(t), Some(sid), Some(out)) = (t, sid, out) else {
        return 0;
    };
    if (plain.is_none() && n != 0) || n > PLAIN_MAX || out.len() < n + OVERHEAD_BYTES || t.next == u64::MAX {
        return 0;
    }
    let plain = plain.unwrap_or(&[]);
    let counter = t.next;
    t.next += 1;
    let mut key = [0u8; KEY_BYTES];
    let mut ad = [0u8; SID_BYTES + HEADER_BYTES];
    let mut ctx = AeadContext::zeroed();
    write_header(out, &t.k, counter);
    compute_subkey(&t.k, counter.wrapping_shr(t.k.epoch_shift), &mut key);
    ad[..SID_BYTES].copy_from_slice(sid);
    ad[SID_BYTES..].copy_from_slice(&out[..HEADER_BYTES]);
    let nonce: [u8; 12] = out[4..16].try_into().expect("nonce");
    ctx.init_ietf(&key, &nonce);
    let (cipher, mac) = out[HEADER_BYTES..HEADER_BYTES + n + 16].split_at_mut(n);
    ctx.write(cipher, mac.try_into().expect("mac"), &ad, &plain[..n]);
    ctx.wipe();
    crypto::wipe(&mut key);
    n + OVERHEAD_BYTES
}
