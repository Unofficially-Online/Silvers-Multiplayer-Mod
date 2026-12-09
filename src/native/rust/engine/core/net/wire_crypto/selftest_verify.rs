//! Known answers run before any key is used: RFC 7693 BLAKE2b, RFC 7748 X25519, RFC 8032 Ed25519, RFC 8439
//! ChaCha20-Poly1305. The relay refuses to start without them.
use x4::crypto::{self, AeadContext};

use super::bytes_decode::unhex;

/// True when `got[0..n]` equals the bytes of `hex` (C's wc_kat_equal; n at most 128).
pub fn is_known_answer(got: &[u8], hex: &[u8], n: usize) -> bool {
    let mut want = [0u8; 128];
    n <= want.len() && unhex(&mut want, hex, n) && got[..n] == want[..n]
}

/// The first failing vector's number 1..=10, or 0 when every vector matches (C's wc_selftest).
pub fn verify_selftest() -> i32 {
    let mut out = [0u8; 128];
    let mut a = [0u8; 32];
    let mut b = [0u8; 32];
    let mut c = [0u8; 32];
    crypto::blake2b(&mut out[..64], b"abc");
    if !is_known_answer(
        &out,
        b"ba80a53f981c4d0d6a2797b69f12f6e94c212f14685ac4b74b12bb6fdbffa2d17d87c5392aab792dc252d5de4533cc9518d38aa8dbf1925ab92386edd4009923",
        64,
    ) {
        return 1;
    }
    unhex(&mut a, b"77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a", 32);
    unhex(&mut b, b"5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb", 32);
    let mut public = [0u8; 32];
    crypto::x25519_public_key(&mut public, &a);
    if !is_known_answer(&public, b"8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a", 32) {
        return 2;
    }
    crypto::x25519_public_key(&mut c, &b);
    if !is_known_answer(&c, b"de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f", 32) {
        return 3;
    }
    let mut shared = [0u8; 32];
    crypto::x25519(&mut shared, &a, &c);
    if !is_known_answer(&shared, b"4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742", 32) {
        return 4;
    }
    const ED: [[&[u8]; 4]; 2] = [
        [
            b"9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
            b"d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
            b"",
            b"e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b",
        ],
        [
            b"4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
            b"3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c",
            b"72",
            b"92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
        ],
    ];
    for vector in ED {
        let mut seed = [0u8; 32];
        let mut sk = [0u8; 64];
        let mut pk = [0u8; 32];
        let mut msg = [0u8; 1];
        let mut sig = [0u8; 64];
        let len = vector[2].len() / 2;
        unhex(&mut seed, vector[0], 32);
        unhex(&mut msg, vector[2], len);
        crypto::ed25519_key_pair(&mut sk, &mut pk, &mut seed);
        if !is_known_answer(&pk, vector[1], 32) {
            return 5;
        }
        crypto::ed25519_sign(&mut sig, &sk, &msg[..len]);
        if !is_known_answer(&sig, vector[3], 64) || !crypto::ed25519_check(&sig, &pk, &msg[..len]) {
            return 6;
        }
        sig[0] ^= 1;
        if crypto::ed25519_check(&sig, &pk, &msg[..len]) {
            return 7;
        }
        crypto::wipe(&mut sk);
    }
    verify_aead()
}

/// RFC 8439 2.8.2: the IETF ChaCha20-Poly1305 of every datagram (wc_selftest's vectors 8..=10), else 0.
fn verify_aead() -> i32 {
    const TEXT: &[u8; 114] = b"Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    let mut key = [0u8; 32];
    let mut nonce = [0u8; 12];
    let mut ad = [0u8; 12];
    let mut cipher = [0u8; 114];
    let mut mac = [0u8; 16];
    let mut plain = [0u8; 114];
    let mut ctx = AeadContext::zeroed();
    for (i, k) in key.iter_mut().enumerate() {
        *k = 0x80 + i as u8;
    }
    unhex(&mut nonce, b"070000004041424344454647", 12);
    unhex(&mut ad, b"50515253c0c1c2c3c4c5c6c7", 12);
    ctx.init_ietf(&key, &nonce);
    ctx.write(&mut cipher, &mut mac, &ad, TEXT);
    if !is_known_answer(
        &cipher,
        b"d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fafb69da92728b",
        48,
    ) || !is_known_answer(
        &cipher[48..],
        b"1a71de0a9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc",
        48,
    ) || !is_known_answer(&cipher[96..], b"3ff4def08e4b7a9de576d26586cec64b6116", 18)
        || !is_known_answer(&mac, b"1ae10b594f09e26a7e902ecbd0600691", 16)
    {
        return 8;
    }
    ctx.init_ietf(&key, &nonce);
    if !ctx.read(&mut plain, &mac, &ad, &cipher) || plain != *TEXT {
        return 9;
    }
    mac[15] ^= 0x80;
    ctx.init_ietf(&key, &nonce);
    if ctx.read(&mut plain, &mac, &ad, &cipher) {
        return 10;
    }
    ctx.wipe();
    0
}
