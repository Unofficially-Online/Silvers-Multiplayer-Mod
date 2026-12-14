//! A digest in pieces on a caller's context, and in one call (C's lockstep_sha256_init / _update / _final and
//! lockstep_sha256), in C's order: the partial block first, whole blocks, the rest kept.
use super::blocks_compress::compress;
use super::types::{BLOCK_BYTES, Context, DIGEST_BYTES, H0};

/// Bytes of the padding buffer (the 0x80 byte, zeros, the bit length).
const PAD_BYTES: usize = 72;

/// Where the bit length starts in the last block.
const LENGTH_AT: usize = 56;

impl Context {
    /// Starts a digest (C's lockstep_sha256_init): the partial block's bytes are left as they were.
    pub fn start(&mut self) {
        self.h = H0;
        self.bytes = 0;
        self.used = 0;
        self.hardware = 0;
    }

    /// Hashes `data` on (C's lockstep_sha256_update).
    pub fn update(&mut self, data: &[u8]) {
        self.bytes = self.bytes.wrapping_add(data.len() as u64);
        let mut rest = data;
        if self.used != 0 {
            let take = (BLOCK_BYTES - self.used).min(rest.len());
            self.block[self.used..self.used + take].copy_from_slice(&rest[..take]);
            self.used += take;
            rest = &rest[take..];
            if self.used < BLOCK_BYTES {
                return;
            }
            compress(&mut self.h, &self.block);
            self.used = 0;
        }
        let mut blocks = rest.chunks_exact(BLOCK_BYTES);
        for block in &mut blocks {
            compress(&mut self.h, block);
        }
        let tail = blocks.remainder();
        if !tail.is_empty() {
            self.block[..tail.len()].copy_from_slice(tail);
            self.used = tail.len();
        }
    }

    /// Ends the digest into `out` (C's lockstep_sha256_final): the padding and the bit length hashed through
    /// `update`, then the words big-endian.
    pub fn finish(&mut self, out: &mut [u8; DIGEST_BYTES]) {
        let bits = self.bytes.wrapping_mul(8);
        let mut pad = [0u8; PAD_BYTES];
        pad[0] = 0x80;
        let n =
            if self.used < LENGTH_AT { LENGTH_AT - self.used } else { LENGTH_AT + BLOCK_BYTES - self.used };
        pad[n..n + 8].copy_from_slice(&bits.to_be_bytes());
        self.update(&pad[..n + 8]);
        for (word, h) in out.chunks_exact_mut(4).zip(self.h) {
            word.copy_from_slice(&h.to_be_bytes());
        }
    }
}

/// The digest of `data` in one call (C's lockstep_sha256).
pub fn digest(data: &[u8]) -> [u8; DIGEST_BYTES] {
    let mut context = Context { h: H0, bytes: 0, block: [0; BLOCK_BYTES], used: 0, hardware: 0 };
    context.start();
    context.update(data);
    let mut out = [0u8; DIGEST_BYTES];
    context.finish(&mut out);
    out
}
