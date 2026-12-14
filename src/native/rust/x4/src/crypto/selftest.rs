//! What x4/tests/test_x4_crypto.c drives: every x4::crypto wrapper on the test's keys, nonces and messages. The C
//! test calls Monocypher directly on the same inputs and compares every output byte and answer, and opens what the
//! other side sealed. Small; linked into the DLL as dead code.
use core::ffi::c_int;

use super::{AeadContext, crypto_blake2b_ctx};
use crate::ffi::{slice, slice_mut};

/// The `N` bytes at `at` as a fixed array (the C test passes buffers of exactly that size).
fn array<'a, const N: usize>(at: *const u8) -> &'a [u8; N] {
    slice(at, N).try_into().expect("crypto selftest array")
}

/// The `N` bytes at `at` as a fixed array to write (the C test passes buffers of exactly that size).
fn array_mut<'a, const N: usize>(at: *mut u8) -> &'a mut [u8; N] {
    slice_mut(at, N).try_into().expect("crypto selftest array")
}

/// BLAKE2b of the message into `hash_len` bytes: kind 0 plain, 1 keyed, 2 streaming (three updates split at
/// `split_a` and `split_b`, both at most `message_len`).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_hash(
    kind: c_int,
    hash: *mut u8,
    hash_len: usize,
    key: *const u8,
    key_len: usize,
    message: *const u8,
    message_len: usize,
    split_a: usize,
    split_b: usize,
) {
    let hash = slice_mut(hash, hash_len);
    let key = slice(key, key_len);
    let message = slice(message, message_len);
    match kind {
        0 => super::blake2b(hash, message),
        1 => super::blake2b_keyed(hash, key, message),
        _ => {
            let mut ctx = crypto_blake2b_ctx::zeroed();
            ctx.init(hash_len);
            ctx.update(&message[..split_a]);
            ctx.update(&message[split_a..split_b]);
            ctx.update(&message[split_b..]);
            ctx.finish(hash);
        }
    }
}

/// ChaCha20-Poly1305 (IETF nonce) seal of `plain` into `cipher` and the 16-byte `mac`; the context is wiped after.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_seal(
    key: *const u8,
    nonce: *const u8,
    ad: *const u8,
    ad_len: usize,
    plain: *const u8,
    cipher: *mut u8,
    text_len: usize,
    mac: *mut u8,
) {
    let mut ctx = AeadContext::zeroed();
    ctx.init_ietf(array(key), array(nonce));
    ctx.write(slice_mut(cipher, text_len), array_mut(mac), slice(ad, ad_len), slice(plain, text_len));
    ctx.wipe();
}

/// ChaCha20-Poly1305 (IETF nonce) open of `cipher` into `plain`: 1 when the tag holds, else 0 (`plain` untouched).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_open(
    key: *const u8,
    nonce: *const u8,
    ad: *const u8,
    ad_len: usize,
    cipher: *const u8,
    plain: *mut u8,
    text_len: usize,
    mac: *const u8,
) -> c_int {
    let mut ctx = AeadContext::zeroed();
    ctx.init_ietf(array(key), array(nonce));
    let ok = ctx.read(slice_mut(plain, text_len), array(mac), slice(ad, ad_len), slice(cipher, text_len));
    ctx.wipe();
    c_int::from(ok)
}

/// X25519: the public key of `secret` and the shared secret of `secret` with `their_public`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_x25519(
    secret: *const u8,
    their_public: *const u8,
    public: *mut u8,
    shared: *mut u8,
) {
    super::x25519_public_key(array_mut(public), array(secret));
    super::x25519(array_mut(shared), array(secret), array(their_public));
}

/// Ed25519: the key pair of `seed` (the seed is wiped, as Monocypher does) and the signature of the message.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_sign(
    seed: *mut u8,
    secret: *mut u8,
    public: *mut u8,
    message: *const u8,
    message_len: usize,
    signature: *mut u8,
) {
    super::ed25519_key_pair(array_mut(secret), array_mut(public), array_mut(seed));
    super::ed25519_sign(array_mut(signature), array(secret), slice(message, message_len));
}

/// Ed25519 check: 1 when `signature` is `public`'s signature of the message, else 0.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_check(
    signature: *const u8,
    public: *const u8,
    message: *const u8,
    message_len: usize,
) -> c_int {
    c_int::from(super::ed25519_check(array(signature), array(public), slice(message, message_len)))
}

/// Constant-time compare: `size` 16 or 32; 1 when equal, else 0.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_equal(size: c_int, a: *const u8, b: *const u8) -> c_int {
    let equal =
        if size == 16 { super::equal16(array(a), array(b)) } else { super::equal32(array(a), array(b)) };
    c_int::from(equal)
}

/// Wipes `len` bytes at `at`.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_wipe(at: *mut u8, len: usize) {
    super::wipe(slice_mut(at, len));
}

/// The size (`which` 0, 1) or alignment (2, 3) of the BLAKE2b state (0, 2) and the AEAD context (1, 3).
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_layout(which: c_int) -> usize {
    match which {
        0 => size_of::<crypto_blake2b_ctx>(),
        1 => size_of::<AeadContext>(),
        2 => align_of::<crypto_blake2b_ctx>(),
        _ => align_of::<AeadContext>(),
    }
}

/// Seals with an AEAD context, wipes it and copies its bytes into `out` (`size_of::<AeadContext>()` bytes): the C
/// test checks they are all zero, as C's `crypto_wipe(&ctx, sizeof ctx)` leaves them.
#[unsafe(no_mangle)]
pub extern "C" fn x4_test_crypto_context_wiped(key: *const u8, nonce: *const u8, out: *mut u8) {
    let mut ctx = AeadContext::zeroed();
    ctx.init_ietf(array(key), array(nonce));
    let mut cipher = [0u8; 5];
    let mut mac = [0u8; 16];
    ctx.write(&mut cipher, &mut mac, &[], b"hello");
    ctx.wipe();
    let bytes = slice_mut(out, size_of::<AeadContext>());
    let (counter, key, nonce) = ctx.parts();
    bytes[..8].copy_from_slice(&counter.to_ne_bytes());
    bytes[8..40].copy_from_slice(key);
    bytes[40..48].copy_from_slice(nonce);
}
